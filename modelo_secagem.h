#ifndef MODELO_SECAGEM_H
#define MODELO_SECAGEM_H

/*
 * Modelos de secagem: regressao linear (tempo restante) e classificador logistico (seco/umido).
 * CONFIGURACAO INICIAL ANALITICA (BASELINE) COM JANELA ACELERADA PARA DEMONSTRACAO AO VIVO.
 */

#define MODELO_N_FEATURES    5
#define MODELO_N_AMOSTRAS    0

/* --- regressao linear --- */
#define MODELO_TREINADO      1
#define MODELO_MAX_MIN       360.0f
#define MODELO_INCERTEZA_MIN 25

static const float MODELO_MEDIA[MODELO_N_FEATURES]  = {45.0f, -0.10f, 35.0f, 45.0f, 60.0f};
static const float MODELO_DESVIO[MODELO_N_FEATURES] = {15.0f,  0.20f,  8.0f, 10.0f, 45.0f};
static const float MODELO_PESO[MODELO_N_FEATURES]   = {50.0f, 12.0f, -8.0f, -5.0f, -40.0f};
static const float MODELO_BIAS = 120.0f;

/* --- classificador seco/umido (janela acelerada para bancada) --- */
#define MODELO_CLS_TREINADO  1
#define CLS_P_ON             0.995f
#define CLS_N_CONSEC         3       // 3 amostras seguidas (30 s) para demonstracao
#define CLS_MIN_ELAPSED_MIN  0.5f    // 30 s minimos para demonstracao

static const float CLS_MEDIA[MODELO_N_FEATURES]  = {50.0f, 0.0f, 30.0f, 40.0f, 1.0f};
static const float CLS_DESVIO[MODELO_N_FEATURES] = {15.0f, 0.5f, 10.0f, 15.0f, 1.0f};
static const float CLS_PESO[MODELO_N_FEATURES]   = {-6.0f, -2.0f, 1.5f, 1.5f, 2.0f};
static const float CLS_BIAS = 4.0f;

static inline float modelo_secagem_prever(const float x[MODELO_N_FEATURES]) {
    float y = MODELO_BIAS;
    for (int i = 0; i < MODELO_N_FEATURES; i++) {
        y += MODELO_PESO[i] * ((x[i] - MODELO_MEDIA[i]) / MODELO_DESVIO[i]);
    }
    return y;
}

static inline float modelo_classificador_logit(const float x[MODELO_N_FEATURES]) {
    float z = CLS_BIAS;
    for (int i = 0; i < MODELO_N_FEATURES; i++) {
        z += CLS_PESO[i] * ((x[i] - CLS_MEDIA[i]) / CLS_DESVIO[i]);
    }
    return z;
}

#endif
