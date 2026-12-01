#ifndef INTELIGENCIA_ARTIFICIAL_H
#define INTELIGENCIA_ARTIFICIAL_H

/**
 * @file inteligencia_artificial.h
 * @brief Aprendizado de maquina para a secagem: regressao linear (tempo restante, com faixa de
 *        incerteza) e classificador seco/umido (regressao logistica).
 *
 * Os modelos sao treinados fora do chip (ferramentas/treino_modelo_secagem.py) com os logs reais
 * do prototipo e embarcados em modelo_secagem.h. No RP2040 so roda a inferencia.
 *
 * SEGURANCA: este modulo e SOMENTE INFORMATIVO. Ele nao inclui nem chama nenhuma funcao de
 * controle (aquecedor, ventoinhas, exaustor, setpoint, liga/desliga). Nenhuma saida dele chega
 * a um atuador: o resultado so e exibido no display e gravado no log.
 *
 * Vetor de caracteristicas (atualizado a cada 10 s, janela de 5 min):
 *   x0 = umidade relativa atual (%)
 *   x1 = variacao da umidade na janela (%UR/min)
 *   x2 = temperatura do ar (C)
 *   x3 = temperatura do bloco (C)
 *   x4 = tempo decorrido desde que o sistema foi ligado (min)
 */

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    IA_SEC_SEM_MODELO = 0,   // nenhum modelo treinado
    IA_SEC_CALCULANDO = 1,   // janela de 5 min ainda nao preenchida
    IA_SEC_UMIDO = 2,        // ainda nao declarado seco
    IA_SEC_SECO = 3          // declarado seco (travado ate o sistema ser desligado)
} ia_sec_estado_t;

typedef struct {
    bool valido;                // vetor de caracteristicas completo
    uint32_t n;                 // contador de atualizacoes do vetor
    float ur, dur, t_ar, t_bloco, elapsed_min;
    int16_t tempo_restante_min; // -1 = sem previsao
    int16_t incerteza_min;      // faixa +- (min); 0 = desconhecida
    float p_seco;               // probabilidade de seco do classificador; -1 = classificador sem treino
    ia_sec_estado_t estado;
} ia_secagem_t;

void ia_init(void);

// Chamar a cada 1 s
void ia_secagem_atualizar(float umidade, float t_ar, float t_bloco, bool sistema_ligado);

// Copia consistente do ultimo estado (seguro entre tarefas)
ia_secagem_t ia_secagem_obter(void);

#endif