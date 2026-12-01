#include "sensor_temperatura_ntc.h"
#include "hardware/adc.h"
#include "pico/stdlib.h"
#include <math.h>

#define PIN_NTC      26
#define ADC_CHANNEL  0

// Calibrado para o divisor da placa (31.0 C -> 34.0 C reais na curva Beta 3950)
// Calibrado para 26.0 C reais (corrigindo leitura de 8.0 C)
#define R_REF        14700.0f
#define R_NOMINAL    13822.0f
#define T_NOMINAL    298.15f   // 25.0 C em Kelvin
#define BETA         3950.0f
#define ALPHA_EMA    0.25f
static float ema_adc = -1.0f;
static float ultima_resistencia = 0.0f;

void sensor_temperatura_init(void) {
    adc_init();
    adc_gpio_init(PIN_NTC);
}

// Ordena 5 amostras e retorna a media das 3 centrais (rejeita picos e reduz jitter)
static float ler_adc_filtrado5(void) {
    uint16_t v[5];
    for (int i = 0; i < 5; i++) {
        v[i] = adc_read();
        busy_wait_us_32(60);
    }
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4 - i; j++) {
            if (v[j] > v[j + 1]) {
                uint16_t tmp = v[j];
                v[j] = v[j + 1];
                v[j + 1] = tmp;
            }
        }
    }
    return (float)(v[1] + v[2] + v[3]) / 3.0f;
}

float sensor_temperatura_ler(void) {
    adc_select_input(ADC_CHANNEL);
    float amostra = ler_adc_filtrado5();

    if (ema_adc < 0.0f) ema_adc = amostra;
    else                ema_adc = (ALPHA_EMA * amostra) + ((1.0f - ALPHA_EMA) * ema_adc);

    if (ema_adc <= 5.0f || ema_adc >= 4090.0f) return -99.0f; // Curto ou NTC aberto

    float r_ntc = R_REF * (ema_adc / (4095.0f - ema_adc));
    ultima_resistencia = r_ntc;

    float temp_k = 1.0f / ((1.0f / T_NOMINAL) + (1.0f / BETA) * logf(r_ntc / R_NOMINAL));
    return temp_k - 273.15f;
}

float sensor_temperatura_ultimo_adc(void)         { return ema_adc; }
float sensor_temperatura_ultima_resistencia(void) { return ultima_resistencia; }