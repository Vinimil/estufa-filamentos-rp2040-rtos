#ifndef INTERFACE_IHM_OLED_H
#define INTERFACE_IHM_OLED_H

#include <stdbool.h>
#include <stdint.h>
#include "inteligencia_artificial.h"

void interface_ihm_init(void);

void interface_ihm_atualizar(float t_ar, float t_bloco, float t_set, float umidade,
                            bool ligado, bool erro, uint8_t cod_erro, uint32_t segundos_on,
                            const ia_secagem_t *ia);

#endif
