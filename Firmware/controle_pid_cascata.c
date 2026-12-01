#include "controle_pid_cascata.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define PIN_RELE_AQUECEDOR   18
#define PIN_RELE_CIRCULACAO  16
#define PIN_RELE_EXAUSTOR    19

#define RELE_ATIVO_BAIXO     1

#define JANELA_RELE_AQ_MS    30000u
#define PULSO_MINIMO_AQ_MS   3000u
#define SETPOINT_AR_MAX      75.0f

// Ganhos ajustados para a inercia termica do ar da camara
#define KP_AR                22.0f
#define KI_AR                0.08f
#define KD_AR                4.0f

static float integral = 0.0f;
static float t_anterior = 25.0f;
static float d_filtrada = 0.0f;
static uint32_t ultimo_tempo_us = 0;
static bool primeira_amostra = true;

static float saida_pct = 0.0f;
static uint8_t fan_pct = 0;
static bool rele_aq_estado = false;
static uint32_t ciclos_rele_aq = 0;
static uint32_t janela_atual_id = 0xFFFFFFFFu;
static bool ja_desligou_na_janela = false;

static inline void acionar_rele(uint gpio, bool ligar) {
#if RELE_ATIVO_BAIXO
    gpio_put(gpio, ligar ? 0 : 1);
#else
    gpio_put(gpio, ligar ? 1 : 0);
#endif
}

static void definir_rele_aquecedor(bool ligar) {
    if (ligar && !rele_aq_estado) ciclos_rele_aq++;
    rele_aq_estado = ligar;
    acionar_rele(PIN_RELE_AQUECEDOR, ligar);
}

void controle_init(void) {
    gpio_init(PIN_RELE_AQUECEDOR);
    acionar_rele(PIN_RELE_AQUECEDOR, false);
    gpio_set_dir(PIN_RELE_AQUECEDOR, GPIO_OUT);

    gpio_init(PIN_RELE_CIRCULACAO);
    acionar_rele(PIN_RELE_CIRCULACAO, false);
    gpio_set_dir(PIN_RELE_CIRCULACAO, GPIO_OUT);

    gpio_init(PIN_RELE_EXAUSTOR);
    acionar_rele(PIN_RELE_EXAUSTOR, false);
    gpio_set_dir(PIN_RELE_EXAUSTOR, GPIO_OUT);

    ultimo_tempo_us = to_us_since_boot(get_absolute_time());
}

static void atualizar_janela_rele(void) {
    uint32_t agora_ms = to_ms_since_boot(get_absolute_time());
    uint32_t id_janela = agora_ms / JANELA_RELE_AQ_MS;
    uint32_t pos_janela = agora_ms % JANELA_RELE_AQ_MS;

    if (id_janela != janela_atual_id) {
        janela_atual_id = id_janela;
        ja_desligou_na_janela = false;
    }

    uint32_t tempo_on_ms = (uint32_t)((saida_pct / 100.0f) * (float)JANELA_RELE_AQ_MS);
    bool ligar = false;

    if (tempo_on_ms >= (JANELA_RELE_AQ_MS - PULSO_MINIMO_AQ_MS)) {
        ligar = true;
        ja_desligou_na_janela = false;
    } else if (tempo_on_ms >= PULSO_MINIMO_AQ_MS) {
        if (!ja_desligou_na_janela && pos_janela < tempo_on_ms) {
            ligar = true;
        } else if (rele_aq_estado) {
            ja_desligou_na_janela = true;
        }
    }

    definir_rele_aquecedor(ligar);
}

void controle_executar_pid(float setpoint_ar, float temp_ar) {
    if (setpoint_ar > SETPOINT_AR_MAX) setpoint_ar = SETPOINT_AR_MAX;

    uint32_t agora_us = to_us_since_boot(get_absolute_time());
    float dt = (float)(agora_us - ultimo_tempo_us) / 1000000.0f;
    if (dt <= 0.001f || dt > 1.0f) dt = 0.2f;
    ultimo_tempo_us = agora_us;

    float erro = setpoint_ar - temp_ar;

    if (primeira_amostra) {
        t_anterior = temp_ar;
        d_filtrada = 0.0f;
        primeira_amostra = false;
    }

    float d_bruta = (temp_ar - t_anterior) / dt;
    t_anterior = temp_ar;
    d_filtrada = 0.2f * d_bruta + 0.8f * d_filtrada;

    if (erro > 3.0f) {
        integral = 0.0f;
        saida_pct = 100.0f;
    } else {
        integral += erro * dt;
        float max_i = 50.0f / KI_AR;
        if (integral > max_i) integral = max_i;
        if (integral < 0.0f)  integral = 0.0f;

        float u = (KP_AR * erro) + (KI_AR * integral) - (KD_AR * d_filtrada);
        if (u > 100.0f) { u = 100.0f; integral -= erro * dt; }
        if (u < 0.0f)   { u = 0.0f;   integral -= erro * dt; }
        saida_pct = u;
    }

    atualizar_janela_rele();
}

void controle_desligar_aquecimento(void) {
    saida_pct = 0.0f;
    definir_rele_aquecedor(false);
    ja_desligou_na_janela = false;
    integral = 0.0f;
    d_filtrada = 0.0f;
    primeira_amostra = true;
    ultimo_tempo_us = to_us_since_boot(get_absolute_time());
}

void controle_circulacao_fan(bool ligar) {
    fan_pct = ligar ? 100 : 0;
    acionar_rele(PIN_RELE_CIRCULACAO, ligar);
}

void controle_exaustao_set(bool ligar) {
    acionar_rele(PIN_RELE_EXAUSTOR, ligar);
}

float obter_saida_pid(void)          { return saida_pct; }
uint8_t obter_fan_percentual(void)   { return fan_pct; }
uint32_t obter_ciclos_rele_aq(void)  { return ciclos_rele_aq; }