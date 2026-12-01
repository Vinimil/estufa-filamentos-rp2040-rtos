#include "sensor_umidade_htu21d.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define I2C_PORT           i2c1
#define SDA_PIN            6
#define SCL_PIN            7
#define HTU21D_ADDR        0x40

#define CMD_SOFT_RESET     0xFE
#define CMD_TRIGGER_TEMP   0xF3
#define CMD_TRIGGER_HUM    0xF5

#define T_CONV_TEMP_MS     60u
#define T_CONV_HUM_MS      25u
#define T_RESET_WAIT_MS    30u
#define INTERVALO_OK_MS    400u
#define INTERVALO_ERRO_MS  50u
#define TIMEOUT_US         5000u
#define VALIDADE_MS        6000u

typedef enum {
    ST_IDLE,
    ST_AGUARDA_TEMP,
    ST_AGUARDA_UMID,
    ST_AGUARDA_RESET
} estado_t;

static estado_t estado = ST_IDLE;
static uint32_t t_disparo = 0;
static uint32_t t_ultimo_ciclo = 0;
static uint32_t t_valida_temp = 0;
static uint32_t t_valida_umid = 0;
static float ultima_temp = 25.0f;
static float ultima_umidade = 45.0f;

static uint32_t cont_leituras_ok = 0;
static uint32_t cont_falhas_i2c = 0;
static uint32_t cont_falhas_crc = 0;
static uint8_t falhas_consecutivas = 0;
static bool htu_presente = false;

static uint32_t agora_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static void configurar_pinos_i2c(void) {
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);
}

// Reinicia completamente o periferico I2C1 e destrava SDA preso em LOW
static void recuperar_barramento_i2c(void) {
    i2c_deinit(I2C_PORT);

    gpio_init(SDA_PIN);
    gpio_set_dir(SDA_PIN, GPIO_IN);
    gpio_pull_up(SDA_PIN);

    gpio_init(SCL_PIN);
    gpio_put(SCL_PIN, 1);
    gpio_set_dir(SCL_PIN, GPIO_OUT);
    busy_wait_us_32(25);

    for (int i = 0; i < 9; i++) {
        gpio_put(SCL_PIN, 0);
        busy_wait_us_32(25);
        gpio_put(SCL_PIN, 1);
        busy_wait_us_32(25);
    }

    gpio_put(SDA_PIN, 0);
    gpio_set_dir(SDA_PIN, GPIO_OUT);
    busy_wait_us_32(25);
    gpio_put(SCL_PIN, 1);
    busy_wait_us_32(25);
    gpio_put(SDA_PIN, 1);
    busy_wait_us_32(25);

    i2c_init(I2C_PORT, 25 * 1000);
    configurar_pinos_i2c();
}

static bool crc_ok(const uint8_t *d, uint8_t crc) {
    uint8_t c = 0;
    for (int i = 0; i < 2; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
    }
    return c == crc;
}

static bool disparar(uint8_t cmd) {
    bool ok = (i2c_write_timeout_us(I2C_PORT, HTU21D_ADDR, &cmd, 1, false, TIMEOUT_US) == 1);
    if (!ok) cont_falhas_i2c++;
    return ok;
}

static bool ler_resultado(float *saida, bool eh_temp) {
    uint8_t b[3];
    if (i2c_read_timeout_us(I2C_PORT, HTU21D_ADDR, b, 3, false, TIMEOUT_US) != 3) {
        cont_falhas_i2c++;
        return false;
    }
    if (!crc_ok(b, b[2])) {
        cont_falhas_crc++;
        return false;
    }
    cont_leituras_ok++;
    uint16_t raw = (uint16_t)(((uint16_t)b[0] << 8) | b[1]) & 0xFFFC;
    if (eh_temp) *saida = -46.85f + 175.72f * ((float)raw / 65536.0f);
    else         *saida = -6.0f + 125.0f * ((float)raw / 65536.0f);
    return true;
}

void sensor_umidade_init(void) {
    i2c_init(I2C_PORT, 25 * 1000);
    recuperar_barramento_i2c();

    htu_presente = disparar(CMD_SOFT_RESET);
    cont_falhas_i2c = 0;
    falhas_consecutivas = 0;
    sleep_ms(20);

    t_valida_temp = agora_ms();
    t_valida_umid = t_valida_temp;
    t_ultimo_ciclo = t_valida_temp;
    estado = ST_IDLE;
}

void sensor_umidade_atualizar(void) {
    uint32_t agora = agora_ms();
    float v;

    if (falhas_consecutivas >= 2) {
        falhas_consecutivas = 0;
        recuperar_barramento_i2c();
        disparar(CMD_SOFT_RESET);
        t_disparo = agora;
        estado = ST_AGUARDA_RESET;
        return;
    }

    switch (estado) {
    case ST_AGUARDA_RESET:
        if (agora - t_disparo >= T_RESET_WAIT_MS) {
            estado = ST_IDLE;
        }
        break;

    case ST_IDLE: {
        uint32_t intervalo = (falhas_consecutivas > 0) ? INTERVALO_ERRO_MS : INTERVALO_OK_MS;
        if (agora - t_ultimo_ciclo < intervalo) break;
        t_ultimo_ciclo = agora;
        if (disparar(CMD_TRIGGER_TEMP)) {
            t_disparo = agora;
            estado = ST_AGUARDA_TEMP;
        } else {
            falhas_consecutivas++;
        }
        break;
    }

    case ST_AGUARDA_TEMP:
        if (agora - t_disparo < T_CONV_TEMP_MS) break;
        if (ler_resultado(&v, true) && v >= -40.0f && v <= 125.0f) {
            ultima_temp = v;
            t_valida_temp = agora;
            falhas_consecutivas = 0;
            if (disparar(CMD_TRIGGER_HUM)) {
                t_disparo = agora;
                estado = ST_AGUARDA_UMID;
            } else {
                falhas_consecutivas++;
                estado = ST_IDLE;
            }
        } else {
            falhas_consecutivas++;
            estado = ST_IDLE;
        }
        break;

    case ST_AGUARDA_UMID:
        if (agora - t_disparo < T_CONV_HUM_MS) break;
        if (ler_resultado(&v, false)) {
            if (v < 0.0f) v = 0.0f;
            if (v > 100.0f) v = 100.0f;
            ultima_umidade = v;
            t_valida_umid = agora;
            falhas_consecutivas = 0;
        } else {
            falhas_consecutivas++;
        }
        estado = ST_IDLE;
        break;
    }
}

float sensor_umidade_ler_temperatura(void) {
    if (agora_ms() - t_valida_temp > VALIDADE_MS) return -99.0f;
    return ultima_temp;
}

float sensor_umidade_ler(void) {
    if (agora_ms() - t_valida_umid > VALIDADE_MS) return -1.0f;
    return ultima_umidade;
}

bool sensor_umidade_presente(void) { return htu_presente; }
uint32_t sensor_umidade_idade_temp_ms(void) { return agora_ms() - t_valida_temp; }
uint32_t sensor_umidade_idade_umid_ms(void) { return agora_ms() - t_valida_umid; }
void sensor_umidade_contadores(uint32_t *ok, uint32_t *falhas_i2c, uint32_t *falhas_crc) {
    *ok = cont_leituras_ok; *falhas_i2c = cont_falhas_i2c; *falhas_crc = cont_falhas_crc;
}