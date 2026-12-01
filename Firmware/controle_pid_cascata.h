#ifndef CONTROLE_PID_CASCATA_H
#define CONTROLE_PID_CASCATA_H

#include <stdint.h>
#include <stdbool.h>

void controle_init(void);
void controle_executar_pid(float setpoint_bloco, float temp_bloco);
void controle_desligar_aquecimento(void);
void controle_circulacao_fan(bool ligar);
void controle_exaustao_set(bool ligar);

float obter_saida_pid(void);
uint8_t obter_fan_percentual(void);
uint32_t obter_ciclos_rele_aq(void);

#endif