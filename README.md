# Estufa Inteligente para Secagem de Filamentos 3D (RP2040 + FreeRTOS)

![C](https://img.shields.io/badge/C-11-00599C?style=flat-square&logo=c&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Raspberry%20Pi%20Pico%20(RP2040)-C51A4A?style=flat-square&logo=raspberrypi&logoColor=white)
![RTOS](https://img.shields.io/badge/RTOS-FreeRTOS%20v11.2.0-2E7D32?style=flat-square)
![Edge ML](https://img.shields.io/badge/Edge%20ML-Embedded%20Inference-FF6F00?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)

Sistema embarcado de controle térmico, desumidificação ativa e inferência preditiva (*Edge Machine Learning*) desenvolvido em **C/C++** sobre o microcontrolador **Raspberry Pi Pico (RP2040)** executando **FreeRTOS**. Projetado para remoção controlada de umidade em polímeros higroscópicos utilizados na manufatura aditiva (PLA, PETG, Nylon, ABS), integrando malha de controle PID sintonizada para a inércia térmica da câmara, modulação proporcional no tempo (TPO) para proteção de relés eletromecânicos, barramentos I²C isolados com autorrecuperação e estimativa embarcada do tempo restante de secagem.

---

## Sumário

- [Visão Geral e Conceito de Engenharia](#visão-geral-e-conceito-de-engenharia)
- [Lista de Materiais (BOM) e Critérios de Seleção](#lista-de-materiais-bom-e-critérios-de-seleção)
- [Arquitetura de Software (FreeRTOS)](#arquitetura-de-software-freertos)
- [Estratégias de Controle e Proteção](#estratégias-de-controle-e-proteção)
- [Mapa de Hardware e Pinagem (RP2040)](#mapa-de-hardware-e-pinagem-rp2040)
- [Estrutura do Repositório](#estrutura-do-repositório)
- [Como Compilar e Gravar](#como-compilar-e-gravar)
- [Operação e Telemetria Serial](#operação-e-telemetria-serial)
- [Autores](#autores)

---

## Visão Geral e Conceito de Engenharia

Filamentos poliméricos absorvem umidade atmosférica por difusão, o que provoca degradação hidrolítica durante a extrusão, falhas de adesão entre camadas e defeitos superficiais (*stringing* e bolhas). Câmaras de secagem comerciais de baixo custo operam tipicamente em malha aberta ou com termostatos *on-off* simples, gerando gradientes térmicos elevados, ausência de renovação controlada do ar úmido saturado e falta de visibilidade sobre o término real do processo.

Este projeto resolve essas limitações por meio de uma arquitetura determinística em tempo real dividida em quatro domínios:

1. **Malha Térmica com Dupla Sensorização:** O aquecimento é controlado diretamente pela temperatura real do ar interno (**HTU21D**), enquanto um segundo sensor em contato térmico direto com o bloco dissipador (**termistor NTC**) atua como barreira operacional de teto térmico (`80 °C`) e malha de *fallback* automático em caso de perda de comunicação com o sensor principal.
2. **Acionamento de Potência Protegido (TPO):** Em vez de chaveamento contínuo de alta frequência que desgasta contatos mecânicos, a saída contínua do controlador PID (`0–100%`) é convertida em pulsos proporcionais dentro de uma janela fixa de `30 s` com pulso mínimo de `3 s`, limitando o desgaste eletromecânico a no máximo 2 ciclos por minuto.
3. **Renovação Ativa de Ar Condicionada à Temperatura:** A exaustão não é acionada com a câmara fria; o sistema aguarda o ar atingir o limiar térmico (`35 °C` a `45 °C`) para maximizar a capacidade higrométrica do ar antes de expulsar a umidade por histerese (`> 35% UR` liga / `< 25% UR` desliga).
4. **Inferência Embarcada (*Edge ML*):** Modelos lineares e logísticos treinados offline a partir de curvas experimentais rodam diretamente no RP2040 sem alocação dinâmica, estimando o tempo restante de secagem (`± incerteza`) e travando o diagnóstico de filamento `SECO`.

---

## Lista de Materiais (BOM) e Critérios de Seleção

Cada componente do sistema foi selecionado com base em requisitos de acoplamento térmico, imunidade a ruído eletromagnético, determinismo de leitura e segurança operacional:

| Item | Componente | Especificação Técnica | Papel no Sistema e Justificativa de Engenharia |
| :---: | :--- | :--- | :--- |
| **01** | **Microcontrolador** | Raspberry Pi Pico (RP2040, Dual-Core ARM Cortex-M0+ @ 125 MHz, ADC 12 bits) | Executa o escalonador FreeRTOS, aquisição analógica filtrada, dois barramentos I²C independentes por hardware e interface USB CDC nativa para telemetria. |
| **02** | **Elemento Aquecedor** | Cartucho aquecedor resistivo acoplado a bloco dissipador de alumínio | Fonte térmica de alta densidade de potência; o bloco de alumínio atua como volante térmico para homogeneizar a transferência de calor por convecção forçada. |
| **03** | **Sensor de Ar e Umidade** | Módulo HTU21D (Digital I²C, resolução 14 bits temp / 12 bits UR, CRC-8) | Mede diretamente o microclima ao redor do carretel. Escolhido pela baixa inércia de resposta, saída calibrada de fábrica e suporte a verificação de integridade CRC-8 contra ruídos de comutação. |
| **04** | **Sensor Térmico do Bloco** | Termistor NTC com divisor resistivo de precisão (`14,7 kΩ`) | Monitora a temperatura superficial do bloco aquecedor (`ADC0 / GP26`). Garante proteção contra superaquecimento local antes que o calor chegue ao filamento e serve como sensor redundante. |
| **05** | **Módulo de Potência** | Módulo Relé Optoacoplado de 3 Canais (*Active-Low*, `0 V = ON`) | Isola galvanicamente os sinais lógicos de `3,3 V` do RP2040 do circuito de potência de carga, com inicialização segura em nível lógico alto antes da habilitação de saída para evitar disparos no *boot*. |
| **06** | **Ventoinha Interna** | Cooler axial DC (circulação interna contínua) | Força a convecção através do bloco dissipador e elimina zonas mortas de temperatura dentro da câmara fechada. |
| **07** | **Exaustor** | Microventilador axial DC (renovação de ar) | Realiza a troca gasosa controlada com o ambiente externo apenas quando a umidade interna ultrapassa `35% UR` e a câmara já atingiu temperatura de trabalho. |
| **08** | **Interface Visual (IHM)** | Display OLED monocromático 0.96" SSD1306 (`128×64 px`, I²C `0x3C`) | Exibe em tempo real temperatura do bloco, temperatura do ar, umidade relativa, *setpoint*, barra de potência PID, status do exaustor e previsão da IA. |
| **09** | **Interface de Comando** | Encoder Rotativo Incremental com chave táctil (`CLK`, `DT`, `BTN`) | Permite ajuste fino contínuo do *setpoint* (`25 °C` a `75 °C`), acionamento rápido e navegação em *presets* por interrupção de hardware sem travar o loop de controle. |

---

## Arquitetura de Software (FreeRTOS)

O firmware utiliza o kernel **FreeRTOS v11.2.0** configurado em modo preemptivo (*tick* de `1 ms`) com `heap_4`, seções críticas (`critical_section_t`) para sincronização determinística entre tarefas e *watchdog* de hardware configurado para `2000 ms`.

| Tarefa | Período | Prioridade | Stack | Responsabilidade |
| :--- | :---: | :---: | :---: | :--- |
| `vTaskControle` | `200 ms` | `4` (Alta) | `768 words` | Leitura filtrada do NTC, verificação de limites de segurança, execução do PID, modulação TPO dos relés, controle da ventoinha e *feed* do *watchdog*. |
| `vTaskSensores` | `25 ms` | `3` | `512 words` | Máquina de estados não bloqueante (`ST_IDLE`, `ST_AGUARDA_TEMP`, `ST_AGUARDA_UMID`, `ST_AGUARDA_RESET`) do HTU21D via `I2C1` e recuperação automática de barramento. |
| `vTaskAmbiente` | `1000 ms` | `2` | `768 words` | Contagem de tempo ativo, controle da exaustão por temperatura e umidade relativa e alimentação do vetor de *features* dos modelos de IA. |
| `vTaskIHMSerial` | `400 ms` | `1` (Baixa) | `768 words` | Renderização do framebuffer do OLED SSD1306 via `I2C0`, leitura não bloqueante de comandos USB Serial e transmissão de telemetria CSV a `1 Hz`. |

---

## Estratégias de Controle e Proteção

### 1. Controlador PID com Rampa Contínua e TPO
* **Rampa de Aquecimento Rápido:** Quando o erro térmico (`setpoint - t_ar`) é superior a `3,0 °C`, o integrador é mantido zerado e a potência é fixada em `100%`, acelerando a subida térmica sem acúmulo de erro (*windup*).
* **Sintonia na Região Linear:** Abaixo de `3,0 °C` de erro, assume o controlador PID (`Kp = 22.0`, `Ki = 0.08`, `Kd = 4.0`) com filtro passa-baixas de primeira ordem na derivada ($\alpha = 0,2$) e saturação dinâmica do termo integral.
* **Modulação TPO (`30 s` / pulso mínimo `3 s`):** Comandos abaixo de `10%` mantêm o relé aberto e comandos acima de `90%` mantêm o relé continuamente fechado na janela, evitando trepidação (*chatter*) de contatos.

### 2. Isolamento e Autorrecuperação I²C
O display OLED e o sensor HTU21D operam em controladores I²C fisicamente separados (`I2C0` a `100 kHz` e `I2C1` a `25 kHz`). Caso um transiente eletromagnético de comutação cause duas falhas consecutivas de ACK ou CRC-8 no HTU21D, o driver executa automaticamente:
1. Desinicialização do periférico `I2C1`;
2. Geração manual de **9 pulsos de clock no `SCL`** seguidos de condição de **STOP** para liberar o escravo caso `SDA` esteja preso em nível baixo;
3. Reinicialização do `I2C1` e envio do comando `CMD_SOFT_RESET (0xFE)` ao sensor.

### 3. Barreiras de Segurança Térmica
* **Teto Operacional do Bloco (`80 °C`):** Pausa temporariamente o aquecedor caso o bloco atinja `80 °C`, retomando automaticamente ao resfriar para `77 °C` (histerese de `3 °C`).
* **Corte Crítico Permanente:** Desliga imediatamente o aquecedor, aciona a ventilação de resfriamento e exige intervenção manual (segurar botão por `3 s` ou comando `reset` com bloco `< 55 °C`) nas seguintes condições:
  * **Código 1:** Bloco `> 90 °C` ou `< -10 °C` (sobretemperatura ou falha física/curto no NTC).
  * **Código 2:** Temperatura do ar `> 72 °C`.
* **Fallback de Sensor de Ar:** Se o HTU21D ficar mais de `6 s` sem amostra válida, o controle migra automaticamente para malha fechada pelo bloco (`55 °C`) sem interromper o ciclo em andamento.

---

## Mapa de Hardware e Pinagem (RP2040)

| Periférico / Função | Pino RP2040 | Interface / Tipo | Detalhes de Configuração |
| :--- | :---: | :---: | :--- |
| **Relé Aquecedor (Cartucho)** | `GP18` | Saída Digital | *Active-Low* (`0 V = ON`), janela TPO de `30 s` |
| **Relé Ventoinha (Circulação)** | `GP16` | Saída Digital | *Active-Low* (`0 V = ON`), ligada durante aquecimento ou bloco `> 45 °C` |
| **Relé Exaustor** | `GP19` | Saída Digital | *Active-Low* (`0 V = ON`), controle por temperatura + umidade |
| **Termistor NTC (Bloco)** | `GP26` (`ADC0`) | Entrada Analógica | Divisor com `R_REF = 14,7 kΩ`, filtro mediana-5 + média móvel exponencial ($\alpha = 0,25$) |
| **Display OLED SSD1306** | `GP4` (SDA) / `GP5` (SCL) | `I2C0` (`100 kHz`) | Endereço `0x3C`, *pull-ups* internos habilitados |
| **Sensor HTU21D (Ar / UR)** | `GP6` (SDA) / `GP7` (SCL) | `I2C1` (`25 kHz`) | Endereço `0x40`, leitura assíncrona com verificação CRC-8 |
| **Encoder Rotativo** | `GP15` (CLK) / `GP14` (DT) | Entrada + IRQ | Interrupção na borda de descida (`debounce` de `40 ms`) |
| **Botão do Encoder** | `GP13` (BTN) | Entrada + IRQ | Clique curto (`50–2999 ms`) \| Clique longo (`>= 3000 ms`) |

---

## Estrutura do Repositório

```text
estufa-filamentos-rp2040-rtos/
├── CMakeLists.txt               # Configuração de build (Pico SDK 2.2.0 + FreeRTOS)
├── FreeRTOSConfig.h             # Parâmetros do kernel FreeRTOS (single-core RP2040)
├── main.c                       # Inicialização, criação das tarefas, proteções e CLI Serial
├── controle_pid_cascata.c       # Controlador PID, rampa contínua e modulador TPO de relés
├── controle_pid_cascata.h       # Interface pública do módulo de controle
├── sensor_temperatura_ntc.c     # Aquisição ADC filtrada e equação Steinhart-Hart (Beta)
├── sensor_temperatura_ntc.h     # Interface pública do sensor NTC
├── sensor_umidade_htu21d.c      # Driver I2C1 não bloqueante com CRC-8 e bus recovery
├── sensor_umidade_htu21d.h      # Interface pública do sensor HTU21D
├── interface_ihm_oled.c         # Máquina de estados da UI, presets e tratamento de IRQs
├── interface_ihm_oled.h         # Interface pública da IHM
├── display_oled_ssd1306.c       # Driver gráfico framebuffer 1024 bytes para SSD1306
├── display_oled_ssd1306.h       # Interface pública do display OLED
├── inteligencia_artificial.c    # Pipeline de extração de features e inferência embarcada
├── inteligencia_artificial.h    # Interface pública do módulo de IA (somente informativo)
├── modelo_secagem.h             # Pesos e parâmetros de normalização dos modelos treinados
├── .gitignore                   # Exclusão de artefatos de build e dependências locais
└── LICENSE                      # Licença MIT
