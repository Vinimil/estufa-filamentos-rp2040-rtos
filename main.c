#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/sync.h"
#include "pico/stdio_usb.h"
#include "hardware/watchdog.h"

#include "FreeRTOS.h"
#include "task.h"

#include "sensor_temperatura_ntc.h"
#include "sensor_umidade_htu21d.h"
#include "controle_pid_cascata.h"
#include "interface_ihm_oled.h"
#include "inteligencia_artificial.h"

#define EXAUSTOR_TEMP_MIN_C          35.0f  // Piso minimo de liberacao do exaustor
#define EXAUSTOR_TEMP_MAX_C          45.0f  // Teto maximo de liberacao do exaustor
#define EXAUSTOR_HISTERESE_C          2.0f  // Histerese para nao oscilar o rele
#define UMIDADE_LIGA_EXAUSTOR        35.0f  // Liga exaustao acima de 35% UR (apos aquecer o ar)
#define UMIDADE_DESLIGA_EXAUSTOR     25.0f  // Desliga abaixo de 25% UR

#define TEMP_TETO_OPERACAO_BLOCO_C   80.0f  // Pausa aquecedor se o bloco atingir 80 C
#define TEMP_LIMITE_BLOCO_C          90.0f  // Corte critico de seguranca do NTC (ERRO_1)
#define TEMP_LIMITE_AR_C             72.0f  // Corte critico de seguranca do ar (ERRO_2)
#define TEMP_RESET_SEGURO_C          55.0f  // Temperatura maxima do bloco para permitir reset

volatile float    g_temp_ar_atual         = 25.0f;
volatile float    g_temp_bloco_atual      = 25.0f;
volatile float    g_umidade_atual         = 50.0f;
volatile float    g_setpoint_temp         = 45.0f;
volatile bool     g_sistema_ligado        = false;
volatile bool     g_erro_critico          = false;
volatile uint8_t  g_codigo_erro           = 0;
volatile bool     g_reset_erro_solicitado = false;
volatile bool     g_exaustor_ligado       = false;
volatile uint32_t g_segundos_ativos       = 0;

critical_section_t rtos_critical_section;

void vApplicationMallocFailedHook(void) {
    controle_desligar_aquecimento();
    taskDISABLE_INTERRUPTS();
    for (;;) { }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)xTask; (void)pcTaskName;
    controle_desligar_aquecimento();
    taskDISABLE_INTERRUPTS();
    for (;;) { }
}

static void registrar_erro(uint8_t codigo) {
    critical_section_enter_blocking(&rtos_critical_section);
    if (!g_erro_critico) {
        g_erro_critico = true;
        g_codigo_erro = codigo;
    }
    g_sistema_ligado = false;
    critical_section_exit(&rtos_critical_section);
}

// Tarefa 1 (200 ms): PID na temperatura do ar + limitador e protecao critica no NTC
static void vTaskControle(void *pvParameters) {
    (void)pvParameters;
    TickType_t wake = xTaskGetTickCount();
    bool bloco_no_teto = false;

    for (;;) {
        watchdog_update();
        float t_bloco = sensor_temperatura_ler();
        float t_ar = sensor_umidade_ler_temperatura();

        critical_section_enter_blocking(&rtos_critical_section);
        g_temp_bloco_atual = t_bloco;
        g_temp_ar_atual = t_ar;
        float setpoint = g_setpoint_temp;
        bool ligado = g_sistema_ligado;
        bool erro = g_erro_critico;
        bool reset = g_reset_erro_solicitado;
        g_reset_erro_solicitado = false;
        critical_section_exit(&rtos_critical_section);

        if (reset && erro && t_bloco > -10.0f && t_bloco < TEMP_RESET_SEGURO_C) {
            critical_section_enter_blocking(&rtos_critical_section);
            g_erro_critico = false;
            g_codigo_erro = 0;
            critical_section_exit(&rtos_critical_section);
            erro = false;
        }

        // Protecao critica permanente do NTC (curto, aberto ou sobretemperatura > 90 C)
        if (t_bloco > TEMP_LIMITE_BLOCO_C || t_bloco < -10.0f) {
            registrar_erro(1);
            erro = true;
            ligado = false;
        }

        // Protecao de sobretemperatura do ar (quando a leitura do HTU21D esta valida)
        if (!erro && t_ar > -90.0f && t_ar > TEMP_LIMITE_AR_C) {
            registrar_erro(2);
            erro = true;
            ligado = false;
        }

        if (ligado && !erro) {
            // Limitador operacional do NTC: pausa aquecimento em 80 C e retoma em 77 C
            if (t_bloco >= TEMP_TETO_OPERACAO_BLOCO_C) {
                bloco_no_teto = true;
            } else if (t_bloco <= (TEMP_TETO_OPERACAO_BLOCO_C - 3.0f)) {
                bloco_no_teto = false;
            }

            if (bloco_no_teto) {
                controle_desligar_aquecimento();
            } else if (t_ar > -90.0f) {
                // Malha principal controlada pela temperatura real do ar
                controle_executar_pid(setpoint, t_ar);
            } else {
                // Fallback seguro caso o HTU21D perca comunicacao temporariamente
                controle_executar_pid(55.0f, t_bloco);
            }

            // Mantem circulacao continua para transferir calor do bloco para o ar
            controle_circulacao_fan(true);
        } else {
            bloco_no_teto = false;
            controle_desligar_aquecimento();
            controle_circulacao_fan(t_bloco > 45.0f);
        }

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(200));
    }
}

// Tarefa 2 (25 ms): Maquina de estados I2C nao-bloqueante do HTU21D
static void vTaskSensores(void *pvParameters) {
    (void)pvParameters;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        sensor_umidade_atualizar();
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(25));
    }
}

// Tarefa 3 (1000 ms): Temporizador, exaustao liberada por temperatura do ar e IA
static void vTaskAmbiente(void *pvParameters) {
    (void)pvParameters;
    TickType_t wake = xTaskGetTickCount();
    bool exaustor_liberado = false;

    for (;;) {
        float umid = sensor_umidade_ler();

        critical_section_enter_blocking(&rtos_critical_section);
        if (umid >= 0.0f) g_umidade_atual = umid;
        if (g_sistema_ligado && !g_erro_critico) g_segundos_ativos++;
        else                                     g_segundos_ativos = 0;

        bool ligado = g_sistema_ligado;
        bool erro = g_erro_critico;
        float t_ar = g_temp_ar_atual;
        float t_bloco = g_temp_bloco_atual;
        float setpoint = g_setpoint_temp;
        bool exa_atual = g_exaustor_ligado;
        critical_section_exit(&rtos_critical_section);

        // Destrava exaustor 5 C abaixo do setpoint (40 C no PLA, 45 C no PETG/Nylon)
        float limiar_libera = setpoint - 5.0f;
        if (limiar_libera < EXAUSTOR_TEMP_MIN_C) limiar_libera = EXAUSTOR_TEMP_MIN_C;
        if (limiar_libera > EXAUSTOR_TEMP_MAX_C) limiar_libera = EXAUSTOR_TEMP_MAX_C;

        if (!ligado || erro || t_ar < -90.0f) {
            exaustor_liberado = false;
        } else if (t_ar >= limiar_libera) {
            exaustor_liberado = true;
        } else if (t_ar < (limiar_libera - EXAUSTOR_HISTERESE_C)) {
            exaustor_liberado = false;
        }

        bool exaustor_final = false;
        if (exaustor_liberado && umid >= 0.0f) {
            if (umid > UMIDADE_LIGA_EXAUSTOR) {
                exaustor_final = true;
            } else if (umid < UMIDADE_DESLIGA_EXAUSTOR) {
                exaustor_final = false;
            } else {
                exaustor_final = exa_atual;
            }
        }

        controle_exaustao_set(exaustor_final);

        critical_section_enter_blocking(&rtos_critical_section);
        g_exaustor_ligado = exaustor_final;
        critical_section_exit(&rtos_critical_section);

        if (umid >= 0.0f && t_ar > -90.0f) {
            ia_secagem_atualizar(umid, t_ar, t_bloco, ligado && !erro);
        }

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000));
    }
}

// Tarefa 4 (400 ms): Atualizacao do OLED e comandos via USB Serial
static void vTaskIHMSerial(void *pvParameters) {
    (void)pvParameters;
    TickType_t wake = xTaskGetTickCount();
    uint32_t ultimo_log_ms = 0;
    char cmd[32];
    uint8_t idx = 0;

    for (;;) {
        critical_section_enter_blocking(&rtos_critical_section);
        float t_ar = g_temp_ar_atual;
        float t_bloco = g_temp_bloco_atual;
        float t_set = g_setpoint_temp;
        float umid = g_umidade_atual;
        bool ligado = g_sistema_ligado;
        bool erro = g_erro_critico;
        uint8_t cod_erro = g_codigo_erro;
        uint32_t segundos = g_segundos_ativos;
        critical_section_exit(&rtos_critical_section);

        ia_secagem_t ia = ia_secagem_obter();
        interface_ihm_atualizar(t_ar, t_bloco, t_set, umid, ligado, erro, cod_erro, segundos, &ia);

        if (stdio_usb_connected()) {
            int c;
            while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
                if (c == '\r' || c == '\n') {
                    if (idx > 0) {
                        cmd[idx] = '\0';
                        if (strcmp(cmd, "ligar") == 0 && !g_erro_critico) g_sistema_ligado = true;
                        else if (strcmp(cmd, "desligar") == 0)            g_sistema_ligado = false;
                        else if (strcmp(cmd, "reset") == 0)               g_reset_erro_solicitado = true;
                        else if (strncmp(cmd, "sp ", 3) == 0) {
                            float v = strtof(cmd + 3, NULL);
                            if (v >= 25.0f && v <= 75.0f) g_setpoint_temp = v;
                        }
                        idx = 0;
                    }
                } else if (idx < sizeof(cmd) - 1) {
                    cmd[idx++] = (char)c;
                }
            }

            uint32_t agora = to_ms_since_boot(get_absolute_time());
            if (agora - ultimo_log_ms >= 1000u) {
                ultimo_log_ms = agora;
                printf("DAT,%lu,%d,%u,%.1f,%.1f,%.1f,%.1f,%.0f,%u,%d,%lu\n",
                       (unsigned long)agora, ligado ? 1 : 0, cod_erro,
                       (double)t_set, (double)t_bloco, (double)t_ar, (double)umid,
                       (double)obter_saida_pid(), (unsigned)obter_fan_percentual(),
                       g_exaustor_ligado ? 1 : 0, (unsigned long)obter_ciclos_rele_aq());
            }
        }

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(400));
    }
}

int main(void) {
    controle_init();
    stdio_init_all();
    sleep_ms(1000);

    critical_section_init(&rtos_critical_section);
    sensor_temperatura_init();
    sensor_umidade_init();
    interface_ihm_init();
    ia_init();

    watchdog_enable(2000, 1);

    xTaskCreate(vTaskControle,  "Controle", 768, NULL, 4, NULL);
    xTaskCreate(vTaskSensores,  "Sensores", 512, NULL, 3, NULL);
    xTaskCreate(vTaskAmbiente,  "Ambiente", 768, NULL, 2, NULL);
    xTaskCreate(vTaskIHMSerial, "IHM",      768, NULL, 1, NULL);

    vTaskStartScheduler();
    controle_desligar_aquecimento();
    for (;;) { }
}