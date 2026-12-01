# Estufa Inteligente para Secagem de Filamentos 3D (RP2040 + FreeRTOS)

Sistema embarcado de controle térmico, desumidificação ativa e inferência embarcada (*Edge ML*) desenvolvido em **C/C++** sobre o **Raspberry Pi Pico (RP2040)** com **FreeRTOS**. Projetado para remoção controlada de umidade em polímeros higroscópicos (PLA, PETG, Nylon), combinando malha de controle PID, modulação proporcional no tempo (TPO) para proteção de relés eletromecânicos, recuperação automática de barramento I²C e estimativa de tempo restante de secagem.

---

## Principais Recursos

- **Arquitetura Multitarefa Determinística (FreeRTOS):** Separação em 4 tarefas periódicas com prioridades distintas e proteção de memória compartilhada via *critical sections* e *watchdog* de hardware (2 s).
- **Controle Térmico PID + TPO (Time Proportional Output):**
  - Rampa contínua (`100%`) até `3,0 °C` abaixo do *setpoint* para aquecimento rápido sem comutações desnecessárias.
  - Malha PID sintonizada para a inércia térmica do ar da câmara (`Kp = 22.0`, `Ki = 0.08`, `Kd = 4.0`) com filtro derivativo e *anti-windup*.
  - Janela TPO de `30 s` com *clamping* mínimo de `3 s` (`10%`), limitando o chaveamento a no máximo 2 ciclos/minuto para estender a vida útil dos contatos do relé.
  - Limitador operacional no bloco aquecedor (`80 °C` com histerese de `3 °C`) e *fallback* automático de controle caso o sensor de ar fique temporariamente indisponível.
- **Barramentos I²C Isolados e Autorrecuperáveis:**
  - `I2C0` (`100 kHz`) dedicado ao display OLED SSD1306.
  - `I2C1` (`25 kHz`) dedicado ao sensor HTU21D com verificação de CRC-8, máquina de estados não bloqueante e rotina automática de destravamento de barramento (9 pulsos de clock no `SCL` + *Stop Condition* + *Soft Reset*) em caso de ruído eletromagnético.
- **Desumidificação Ativa com Histerese:** Liberação da exaustão condicionada à temperatura interna da câmara (`35 °C` a `45 °C`) e controle de umidade relativa com histerese (`> 35% UR` liga / `< 25% UR` desliga).
- **Inferência Embarcada (Machine Learning no RP2040):**
  - Regressão linear multivariável para estimativa de tempo restante de secagem (`± incerteza`).
  - Classificador logístico com trava de estabilidade para detecção automática do estado `SECO`.
- **IHM Local + Telemetria USB Serial:** Interface via display OLED 128×64 e encoder rotativo com interrupções, além de streaming de dados em CSV (`1 Hz`) e comandos via USB CDC.

---

## Arquitetura de Software (FreeRTOS)

| Tarefa | Período | Prioridade | Responsabilidade |
| :--- | :---: | :---: | :--- |
| `vTaskControle` | `200 ms` | `4` (Alta) | Leitura do NTC, execução do PID, modulação TPO dos relés, proteções térmicas e *watchdog* |
| `vTaskSensores` | `25 ms` | `3` | Máquina de estados I²C assíncrona do HTU21D e recuperação automática de falhas |
| `vTaskAmbiente` | `1000 ms` | `2` | Temporizador de ciclo, lógica de exaustão por umidade e atualização dos modelos de IA |
| `vTaskIHMSerial` | `400 ms` | `1` (Baixa) | Atualização do display OLED SSD1306, parser de comandos USB e log CSV (`1 Hz`) |

---

## Mapa de Hardware e Pinagem (RP2040)

| Periférico / Função | Pino RP2040 | Interface / Tipo | Observações |
| :--- | :---: | :---: | :--- |
| **Relé Aquecedor (Cartucho)** | `GP18` | Saída Digital | *Active-Low* (`0 V = ON`), janela TPO de 30 s |
| **Relé Ventoinha (Circulação)** | `GP16` | Saída Digital | *Active-Low* (`0 V = ON`), circulação interna contínua |
| **Relé Exaustor** | `GP19` | Saída Digital | *Active-Low* (`0 V = ON`), renovação de ar úmido |
| **Termistor NTC (Bloco)** | `GP26` (`ADC0`) | Entrada Analógica | Divisor com resistor de `14,7 kΩ`, filtro mediana-5 + EMA |
| **Display OLED SSD1306** | `GP4` (SDA) / `GP5` (SCL) | `I2C0` (`100 kHz`) | Endereço `0x3C`, 128×64 px |
| **Sensor HTU21D (Ar / UR)** | `GP6` (SDA) / `GP7` (SCL) | `I2C1` (`25 kHz`) | Endereço `0x40`, CRC-8 ativo |
| **Encoder Rotativo** | `GP15` (CLK) / `GP14` (DT) | Entrada + IRQ | Ajuste direto de *setpoint* (`25 °C` a `75 °C`) |
| **Botão do Encoder** | `GP13` (BTN) | Entrada + IRQ | Clique curto: Liga/Desliga \| Segurar 3 s: Presets / Reset |

---

## Estrutura do Projeto

```text
├── CMakeLists.txt               # Configuração de build (Pico SDK 2.2.0 + FreeRTOS)
├── FreeRTOSConfig.h             # Parâmetros do kernel FreeRTOS (single-core RP2040)
├── main.c                       # Inicialização, tarefas FreeRTOS, proteções e CLI Serial
├── controle_pid_cascata.c/.h    # Controlador PID, rampa contínua e modulador TPO de relés
├── sensor_temperatura_ntc.c/.h  # Aquisição ADC filtrada e equação Beta do termistor NTC
├── sensor_umidade_htu21d.c/.h   # Driver I2C1 não bloqueante com CRC-8 e bus recovery
├── interface_ihm_oled.c/.h      # Máquina de estados da UI, menus de presets e IRQs do encoder
├── display_oled_ssd1306.c/.h    # Driver gráfico framebuffer para SSD1306 (I2C0)
├── inteligencia_artificial.c/.h # Pipeline de extração de features e inferência embarcada
└── modelo_secagem.h             # Pesos e parâmetros de normalização dos modelos treinados
