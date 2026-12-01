#ifndef SENSOR_TEMPERATURA_NTC_H
#define SENSOR_TEMPERATURA_NTC_H

void sensor_temperatura_init(void);
float sensor_temperatura_ler(void);
float sensor_temperatura_ultimo_adc(void);            // ADC filtrado (0..4095)
float sensor_temperatura_ultima_resistencia(void);    // ohms

#endif