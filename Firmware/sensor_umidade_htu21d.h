#ifndef SENSOR_UMIDADE_HTU21D_H
#define SENSOR_UMIDADE_HTU21D_H

void sensor_umidade_init(void);
void sensor_umidade_atualizar(void);          // chamar a cada ~20 ms
float sensor_umidade_ler(void);               // -1.0 se dado velho
float sensor_umidade_ler_temperatura(void);   // -99.0 se dado velho

#include <stdbool.h>
#include <stdint.h>
bool sensor_umidade_presente(void);                 // HTU21D respondeu no boot
uint32_t sensor_umidade_idade_temp_ms(void);        // idade da ultima leitura valida de temperatura
uint32_t sensor_umidade_idade_umid_ms(void);        // idade da ultima leitura valida de umidade
void sensor_umidade_contadores(uint32_t *ok, uint32_t *falhas_i2c, uint32_t *falhas_crc);

#endif