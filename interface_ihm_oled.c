#include "interface_ihm_oled.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"
#include "pico/sync.h"
#include "display_oled_ssd1306.h"
#include "controle_pid_cascata.h"
#include <stdio.h>
#include <math.h>

extern volatile float g_setpoint_temp;
extern volatile bool g_sistema_ligado;
extern volatile bool g_erro_critico;
extern volatile bool g_reset_erro_solicitado;
extern volatile bool g_exaustor_ligado;
extern critical_section_t rtos_critical_section;

#define PIN_ENC_CLK 15
#define PIN_ENC_DT  14
#define PIN_ENC_BTN 13

typedef enum {
    UI_NORMAL = 0,
    UI_PRESETS = 1
} ui_modo_t;

static volatile ui_modo_t g_ui_modo = UI_NORMAL;
static volatile int8_t g_preset_idx = 0;
static uint32_t ultimo_irq_ms = 0;
static uint32_t btn_press_ms = 0;

static const struct {
    const char *nome;
    float temp;
} presets[3] = {
    {"PLA",   45.0f},
    {"PETG",  55.0f},
    {"NYLON", 65.0f}
};

static void escrever_linha(uint8_t linha, const char *texto) {
    char buf[22];
    snprintf(buf, sizeof(buf), "%-21s", texto);
    display_oled_set_cursor(0, linha);
    display_oled_print(buf);
}

static void encoder_irq_handler(uint gpio, uint32_t events) {
    uint32_t agora = to_ms_since_boot(get_absolute_time());
    critical_section_enter_blocking(&rtos_critical_section);

    if (gpio == PIN_ENC_CLK && (agora - ultimo_irq_ms > 40)) {
        bool horario = gpio_get(PIN_ENC_DT);
        if (!g_erro_critico) {
            if (g_ui_modo == UI_NORMAL) {
                g_setpoint_temp += horario ? 1.0f : -1.0f;
                if (g_setpoint_temp > 75.0f) g_setpoint_temp = 75.0f;
                if (g_setpoint_temp < 25.0f) g_setpoint_temp = 25.0f;
            } else {
                g_preset_idx = (int8_t)((g_preset_idx + (horario ? 1 : 2)) % 3);
            }
        }
        ultimo_irq_ms = agora;
    }

    if (gpio == PIN_ENC_BTN) {
        if (events & GPIO_IRQ_EDGE_FALL) {
            btn_press_ms = agora;
            ultimo_irq_ms = agora;
        } else if (events & GPIO_IRQ_EDGE_RISE) {
            uint32_t duracao = agora - btn_press_ms;
            if (duracao >= 3000) {
                if (g_erro_critico) {
                    g_reset_erro_solicitado = true;
                } else {
                    g_ui_modo = (g_ui_modo == UI_NORMAL) ? UI_PRESETS : UI_NORMAL;
                }
            } else if (duracao >= 50 && !g_erro_critico) {
                if (g_ui_modo == UI_PRESETS) {
                    g_setpoint_temp = presets[g_preset_idx].temp;
                    g_ui_modo = UI_NORMAL;
                } else {
                    g_sistema_ligado = !g_sistema_ligado;
                }
            }
            ultimo_irq_ms = agora;
        }
    }

    critical_section_exit(&rtos_critical_section);
}

void interface_ihm_init(void) {
    const uint pinos[3] = {PIN_ENC_CLK, PIN_ENC_DT, PIN_ENC_BTN};
    for (int i = 0; i < 3; i++) {
        gpio_init(pinos[i]);
        gpio_set_dir(pinos[i], GPIO_IN);
        gpio_pull_up(pinos[i]);
    }
    gpio_set_irq_enabled_with_callback(PIN_ENC_CLK, GPIO_IRQ_EDGE_FALL, true, &encoder_irq_handler);
    gpio_set_irq_enabled(PIN_ENC_BTN, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true);
    display_oled_init();
}

void interface_ihm_atualizar(float t_ar, float t_bloco, float t_set, float umidade,
                             bool ligado, bool erro, uint8_t cod_erro, uint32_t segundos_on,
                             const ia_secagem_t *ia) {
    display_oled_clear_buffer();

    static uint8_t ultima_tela = 255;
    uint8_t tela = erro ? 0 : ((g_ui_modo == UI_PRESETS) ? 1 : 2);
    if (tela != ultima_tela) {
        display_oled_clear();
        ultima_tela = tela;
    }

    char titulo[24], l1[24], l2[24], l3[24], l4[24];

    if (erro) {
        escrever_linha(1, "! ERRO CRITICO !");
        if (cod_erro == 1)      snprintf(l2, sizeof(l2), "Cod1: Bloco > 90C");
        else if (cod_erro == 2) snprintf(l2, sizeof(l2), "Cod2: T.Ar > 72C");
        else if (cod_erro == 3) snprintf(l2, sizeof(l2), "Cod3: Sensor HTU21D");
        else                    snprintf(l2, sizeof(l2), "Cod Erro: %u", cod_erro);
        escrever_linha(3, l2);
        escrever_linha(7, "Segure 3s p/ Reset");
    } else if (g_ui_modo == UI_PRESETS) {
        escrever_linha(0, "=== MENU PRESETS ===");
        for (int i = 0; i < 3; i++) {
            snprintf(l1, sizeof(l1), "%s [%d] %-5s (%.0fC)",
                     (g_preset_idx == i) ? ">" : " ", i + 1, presets[i].nome, (double)presets[i].temp);
            escrever_linha((uint8_t)(2 + i * 2), l1);
        }
        escrever_linha(7, "Click:OK  Hold:Sair");
    } else {
        snprintf(l1, sizeof(l1), "Blk:%.1fC  Sp:%.0fC", (double)t_bloco, (double)t_set);
        snprintf(l2, sizeof(l2), "Ar:%.1fC U:%.0f%% EX:%s",
                 (double)t_ar, (double)umidade, g_exaustor_ligado ? "ON" : "OF");

        if (ligado) {
            int h = (int)(segundos_on / 3600u);
            int m = (int)((segundos_on % 3600u) / 60u);
            const char *st = (t_ar > -90.0f && fabsf(t_ar - t_set) <= 1.5f) ? "[ESTAVEL]" : "AQUECENDO";
            snprintf(l3, sizeof(l3), "%-9s  %02dh:%02dm", st, h, m);

            float limiar_ex = t_set - 5.0f;
            if (limiar_ex < 35.0f) limiar_ex = 35.0f;
            if (limiar_ex > 45.0f) limiar_ex = 45.0f;

            if (ia && ia->estado == IA_SEC_SECO) {
                snprintf(l4, sizeof(l4), "SECO! Pode desligar");
            } else if (ia && ia->tempo_restante_min > 0) {
                snprintf(l4, sizeof(l4), "Falta %02dh%02d +- %dm",
                         ia->tempo_restante_min / 60, ia->tempo_restante_min % 60, (int)ia->incerteza_min);
            } else if (t_ar > -90.0f && t_ar < limiar_ex) {
                snprintf(l4, sizeof(l4), "Aquec. ar (<%.0fC)...", (double)limiar_ex);
            } else {
                snprintf(l4, sizeof(l4), "Rele AQ: %lu ciclos", (unsigned long)obter_ciclos_rele_aq());
            }

            char barra[6];
            int n = (int)(obter_saida_pid() / 20.0f);
            if (n > 5) n = 5;
            for (int i = 0; i < 5; i++) {
                barra[i] = (i < n) ? '#' : '-';
            }
            barra[5] = '\0';
            snprintf(titulo, sizeof(titulo), "ESTUFA  PWR[%s]", barra);
        } else {
            snprintf(titulo, sizeof(titulo), "ESTUFA FILAMENTOS");
            snprintf(l3, sizeof(l3), "Status: DESLIGADO");
            snprintf(l4, sizeof(l4), "Click:ON  Hold3s:Menu");
        }

        escrever_linha(0, titulo);
        escrever_linha(2, l1);
        escrever_linha(4, l2);
        escrever_linha(6, l3);
        escrever_linha(7, l4);
    }

    display_oled_update();
}