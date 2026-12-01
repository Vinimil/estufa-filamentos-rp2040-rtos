/**
 * @file inteligencia_artificial.c
 * @brief Inferencia dos modelos de secagem no RP2040 (regressao linear + classificador seco/umido).
 * @author Vinicius Filgueiras dos Santos | IMT - Eng. Controle e Automacao
 *
 * MODULO SOMENTE INFORMATIVO: nao inclui cabecalhos de controle e nao comanda nenhum atuador.
 *
 * Regra de decisao "SECO" (evita declaracoes precipitadas e oscilacao):
 *   - so conta quando p(seco) >= CLS_P_ON e o sistema ja esta ligado ha CLS_MIN_ELAPSED_MIN;
 *   - exige CLS_N_CONSEC atualizacoes SEGUIDAS nessas condicoes (qualquer falha zera a contagem);
 *   - depois de declarado, o estado fica TRAVADO ate o sistema ser desligado (nunca volta a "umido"
 *     na mesma sessao), logo nao ha alternancia seco/umido.
 */

#include "inteligencia_artificial.h"
#include "modelo_secagem.h"
#include "pico/stdlib.h"
#include "pico/sync.h"
#include <math.h>

extern critical_section_t rtos_critical_section;

#define PERIODO_AMOSTRA_MS  10000u   // uma amostra de umidade a cada 10 s
#define N_AMOSTRAS          4        // 4 amostras = 30 s (demonstracao)       // 31 amostras = 30 intervalos = 300 s
#define JANELA_MIN          0.5f     // janela de 0,5 min (demonstracao)     // duracao da janela da derivada (min)

#define ALGUM_MODELO (MODELO_TREINADO || MODELO_CLS_TREINADO)

static float buf_ur[N_AMOSTRAS];
static uint8_t idx_buf = 0;
static uint8_t cont_buf = 0;
static uint32_t t_inicio_ms = 0;
static uint32_t t_ultima_amostra_ms = 0;
static bool sessao_ativa = false;
static uint16_t cont_seco = 0;       // atualizacoes seguidas com p >= CLS_P_ON
static bool seco_travado = false;
static ia_secagem_t estado;

static ia_sec_estado_t estado_inicial(void) {
    return ALGUM_MODELO ? IA_SEC_CALCULANDO : IA_SEC_SEM_MODELO;
}

void ia_init(void) {
    sessao_ativa = false;
    idx_buf = 0;
    cont_buf = 0;
    cont_seco = 0;
    seco_travado = false;
    estado.valido = false;
    estado.n = 0;
    estado.ur = estado.dur = estado.t_ar = estado.t_bloco = estado.elapsed_min = 0.0f;
    estado.tempo_restante_min = -1;
    estado.incerteza_min = 0;
    estado.p_seco = -1.0f;
    estado.estado = estado_inicial();
}

static void publicar(const ia_secagem_t *novo) {
    critical_section_enter_blocking(&rtos_critical_section);
    estado = *novo;
    critical_section_exit(&rtos_critical_section);
}

ia_secagem_t ia_secagem_obter(void) {
    critical_section_enter_blocking(&rtos_critical_section);
    ia_secagem_t copia = estado;
    critical_section_exit(&rtos_critical_section);
    return copia;
}

void ia_secagem_atualizar(float umidade, float t_ar, float t_bloco, bool sistema_ligado) {
    uint32_t agora = to_ms_since_boot(get_absolute_time());

    if (!sistema_ligado) {
        // Fim da sessao: zera tudo, inclusive o travamento de "seco"
        if (sessao_ativa || seco_travado) {
            sessao_ativa = false;
            seco_travado = false;
            cont_seco = 0;
            idx_buf = 0;
            cont_buf = 0;
            ia_secagem_t zerado = ia_secagem_obter();
            zerado.valido = false;
            zerado.tempo_restante_min = -1;
            zerado.incerteza_min = 0;
            zerado.p_seco = -1.0f;
            zerado.estado = estado_inicial();
            publicar(&zerado);
        }
        return;
    }

    if (!sessao_ativa) {
        sessao_ativa = true;
        idx_buf = 0;
        cont_buf = 0;
        cont_seco = 0;
        seco_travado = false;
        t_inicio_ms = agora;
        t_ultima_amostra_ms = agora - PERIODO_AMOSTRA_MS;   // primeira amostra imediata
    }

    if (agora - t_ultima_amostra_ms < PERIODO_AMOSTRA_MS) return;
    t_ultima_amostra_ms = agora;

    buf_ur[idx_buf] = umidade;
    idx_buf = (uint8_t)((idx_buf + 1) % N_AMOSTRAS);
    if (cont_buf < N_AMOSTRAS) cont_buf++;

    ia_secagem_t novo = ia_secagem_obter();
    if (cont_buf < N_AMOSTRAS) {
        // Janela de 5 min ainda nao preenchida
        novo.valido = false;
        novo.tempo_restante_min = -1;
        novo.incerteza_min = 0;
        novo.p_seco = -1.0f;
        novo.estado = estado_inicial();
        publicar(&novo);
        return;
    }

    float mais_antiga = buf_ur[idx_buf];   // com o buffer cheio, idx_buf aponta para a mais antiga
    novo.ur = umidade;
    novo.dur = (umidade - mais_antiga) / JANELA_MIN;
    novo.t_ar = t_ar;
    novo.t_bloco = t_bloco;
    novo.elapsed_min = (float)(agora - t_inicio_ms) / 60000.0f;
    novo.valido = true;
    novo.n++;

#if MODELO_TREINADO || MODELO_CLS_TREINADO
    const float x[MODELO_N_FEATURES] = { novo.ur, novo.dur, novo.t_ar, novo.t_bloco, novo.elapsed_min };
#endif

    // ---------------- regressao linear: tempo restante +- incerteza ----------------
    novo.tempo_restante_min = -1;
    novo.incerteza_min = 0;
#if MODELO_TREINADO
    {
        float y = modelo_secagem_prever(x);
        if (y < 0.0f) y = 0.0f;
        if (y > MODELO_MAX_MIN) y = MODELO_MAX_MIN;
        int16_t minutos = (int16_t)(y + 0.5f);
        if (minutos < 1) minutos = 1;          // "0" so vem do classificador (seco declarado)
        int16_t inc = MODELO_INCERTEZA_MIN;
        if (inc > minutos) inc = minutos;
        novo.tempo_restante_min = minutos;
        novo.incerteza_min = inc;
    }
#endif

    // ---------------- classificador seco/umido: probabilidade + regra travada ----------------
    novo.p_seco = -1.0f;
#if MODELO_CLS_TREINADO
    {
        float z = modelo_classificador_logit(x);
        if (z > 30.0f) z = 30.0f;
        if (z < -30.0f) z = -30.0f;
        float p = 1.0f / (1.0f + expf(-z));
        novo.p_seco = p;

        if (!seco_travado) {
            if (p >= CLS_P_ON && novo.elapsed_min >= CLS_MIN_ELAPSED_MIN) {
                if (cont_seco < 0xFFFFu) cont_seco++;
                if (cont_seco >= CLS_N_CONSEC) seco_travado = true;
            } else {
                cont_seco = 0;
            }
        }
    }
#endif

    if (seco_travado) {
        novo.estado = IA_SEC_SECO;
        novo.tempo_restante_min = 0;
        novo.incerteza_min = 0;
    } else {
        novo.estado = ALGUM_MODELO ? IA_SEC_UMIDO : IA_SEC_SEM_MODELO;
    }

    publicar(&novo);
}
