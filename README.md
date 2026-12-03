# Estufa Inteligente para Secagem de Filamentos 3D (RP2040 + FreeRTOS)

![C](https://img.shields.io/badge/C-11-00599C?style=flat-square&logo=c&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Raspberry%20Pi%20Pico%20(RP2040)-C51A4A?style=flat-square&logo=raspberrypi&logoColor=white)
![RTOS](https://img.shields.io/badge/RTOS-FreeRTOS%20v11.2.0-2E7D32?style=flat-square)
![Edge ML](https://img.shields.io/badge/Edge%20ML-Embedded%20Inference-FF6F00?style=flat-square)
![Academic](https://img.shields.io/badge/IMT-Engenharia%20de%20Controle%20e%20Automa%C3%A7%C3%A3o-1565C0?style=flat-square)

Sistema embarcado determinístico de controle térmico, desumidificação ativa por histerese acoplada e inferência preditiva (*Edge Machine Learning*) desenvolvido em **C11** sobre o microcontrolador **Raspberry Pi Pico (RP2040)** executando o kernel **FreeRTOS**. Projetado para remoção controlada de umidade absorvida em polímeros higroscópicos aplicados à manufatura aditiva (**PLA, PETG, Nylon, ABS**), integrando malha de controle PID sintonizada para a inércia térmica da câmara, modulação proporcional no tempo (TPO) para preservação de relés eletromecânicos, barramentos I²C fisicamente isolados com autorrecuperação e estimativa embarcada em tempo real do tempo restante de secagem.

---

## Sumário

- [1. Motivação e Conceito de Engenharia](#1-motivação-e-conceito-de-engenharia)
- [2. Lista de Materiais (BOM) e Critérios de Projeto](#2-lista-de-materiais-bom-e-critérios-de-projeto)
- [3. Arquitetura de Hardware e Pinagem (RP2040)](#3-arquitetura-de-hardware-e-pinagem-rp2040)
- [4. Arquitetura de Software em Tempo Real (FreeRTOS)](#4-arquitetura-de-software-em-tempo-real-freertos)
- [5. Modelagem Matemática, Controle e Aquisição](#5-modelagem-matemática-controle-e-aquisição)
- [6. Inteligência Artificial Embarcada (Edge ML)](#6-inteligência-artificial-embarcada-edge-ml)
- [7. Segurança Funcional e Tolerância a Falhas](#7-segurança-funcional-e-tolerância-a-falhas)
- [8. Estrutura do Repositório](#8-estrutura-do-repositório)
- [9. Interface de Operação e Telemetria USB](#9-interface-de-operação-e-telemetria-usb)
- [10. Autores](#10-autores)

---

## 1. Motivação e Conceito de Engenharia

Termoplásticos utilizados em impressão 3D (especialmente PETG, Nylon/Poliamida e PLA) são higroscópicos e absorvem moléculas de água por difusão atmosférica. Durante a extrusão acima de **200 °C**, a umidade retida vaporiza instantaneamente no bico extrusor, causando degradação hidrolítica das cadeias poliméricas, microbolhas internas, perda de resistência mecânica entre camadas e defeitos superficiais severos (*stringing* e *oozing*).

Secadores comerciais de baixo custo operam em malha aberta ou com controle *on-off* simples baseado apenas na temperatura da resistência, acarretando três falhas clássicas de engenharia:
1. **Gradiente térmico elevado:** O elemento aquecedor atinge temperaturas altas enquanto o ar ao redor do carretel permanece frio ou estratificado.
2. **Saturação higrométrica da câmara:** Sem troca gasosa controlada, a umidade evaporada do filamento permanece confinada na câmara fechada, reduzindo o gradiente de pressão de vapor e estagnando a secagem.
3. **Ausência de critério de término:** Temporizadores fixos desperdiçam energia em filamentos pouco úmidos ou interrompem o ciclo prematuramente em carretéis saturados.

Este sistema resolve os três problemas por meio de quatro pilares arquiteturais:
* **Sensorização Térmica Dual (Ar + Bloco):** A malha de controle atua diretamente sobre a temperatura real do ar interno (**HTU21D**), enquanto um segundo sensor acoplado ao bloco dissipador (**NTC**) atua como limitador operacional de teto térmico (**80 °C**) e sensor de *fallback* automático.
* **Modulação TPO para Relés Eletromecânicos:** A saída contínua do PID (**0 a 100%**) é modulada em pulsos proporcionais dentro de uma janela fixa de **30 s** com pulso mínimo de **3 s**, limitando o desgaste mecânico a no máximo 2 comutações por minuto.
* **Exaustão Condicionada à Energia Térmica:** O exaustor permanece bloqueado enquanto a câmara aquece, sendo liberado apenas após o ar atingir **35 °C a 45 °C** (onde a capacidade de retenção de vapor d'água do ar é elevada) e acionado por histerese de umidade relativa.
* **Inferência Embarcada sem Alocação Dinâmica:** Dois modelos preditivos (Regressão Linear e Classificador Logístico) rodam em aritmética de ponto flutuante simples diretamente no RP2040, fornecendo estimativa de tempo restante e detecção travada de filamento seco.

---

## 2. Lista de Materiais (BOM) e Critérios de Projeto

A seleção de cada componente foi guiada por requisitos de acoplamento térmico, imunidade a ruído eletromagnético (EMI), determinismo temporal e segurança contra falhas de hardware:

| Item | Componente | Especificação Técnica | Critério de Seleção e Função no Sistema |
| :---: | :--- | :--- | :--- |
| **01** | **Microcontrolador** | Raspberry Pi Pico (RP2040, Dual-Core ARM Cortex-M0+ @ 125 MHz, 264 KB SRAM, ADC 12 bits) | Suporta escalonamento preemptivo FreeRTOS, dois periféricos I²C independentes por hardware para isolar o barramento de sensores do barramento de interface e USB CDC nativo para telemetria. |
| **02** | **Elemento Aquecedor** | Cartucho aquecedor resistivo acoplado a bloco dissipador de alumínio | Fonte térmica compacta de alta densidade; o bloco de alumínio funciona como capacitância térmica distribuída, amortecendo picos de temperatura e transferindo calor por convecção forçada. |
| **03** | **Sensor de Ar e Umidade** | Módulo HTU21D (Digital I²C, resolução 14 bits Temp / 12 bits UR, CRC-8) | Mede o microclima real ao redor do carretel com baixa inércia térmica. Escolhido pela calibração de fábrica e verificação de integridade **CRC-8** em cada pacote, descartando leituras corrompidas por ruído de comutação. |
| **04** | **Sensor Térmico do Bloco** | Termistor NTC em divisor resistivo de precisão (R_ref = 14,7 kΩ) | Acoplado mecanicamente ao bloco aquecedor (`ADC0 / GP26`). Garante resposta instantânea a sobretemperatura local antes que o excesso de calor alcance o polímero. |
| **05** | **Módulo de Potência** | Módulo Relé Optoacoplado de 3 Canais (*Active-Low*, 0 V = ON) | Isola galvanicamente a lógica de 3,3 V do RP2040 das cargas de potência. Os pinos são inicializados em nível lógico alto antes da habilitação de saída, eliminando disparos espúrios no *boot*. |
| **06** | **Ventoinha de Circulação** | Cooler axial DC (convecção interna forçada) | Homogeneíza a temperatura interna da câmara, elimina bolsões de ar estagnado e acelera a transferência convectiva do bloco dissipador para o ar. |
| **07** | **Exaustor** | Microventilador axial DC (renovação gasosa) | Expulsa o ar quente e úmido para o ambiente externo somente quando o ar já atingiu temperatura de trabalho e a umidade relativa supera 35%. |
| **08** | **Display Gráfico (IHM)** | OLED monocromático 0.96" SSD1306 (128 × 64 px, I²C `0x3C`) | Apresenta temperatura do bloco, temperatura do ar, umidade relativa, *setpoint*, barra gráfica de potência PID, status do exaustor, cronômetro e diagnóstico da IA. |
| **09** | **Seletor Rotativo** | Encoder Incremental com chave táctil (`CLK`, `DT`, `BTN`) | Ajuste contínuo do *setpoint* (25 °C a 75 °C), acionamento rápido e seleção de perfis por interrupção externa (`GPIO IRQ`) com *debounce* em hardware/software. |

---

## 3. Arquitetura de Hardware e Pinagem (RP2040)

Os barramentos I²C do display e do sensor ambiental são separados fisicamente em controladores distintos (`I2C0` e `I2C1`) para impedir que uma eventual falha elétrica ou travamento de barramento no interior da câmara térmica interrompa a atualização da interface com o usuário.

| Periférico / Canal | Pino RP2040 | Interface / Modo | Parâmetros Elétricos e Lógicos |
| :--- | :---: | :---: | :--- |
| **Relé 1 — Aquecedor** | `GP18` | Saída Digital | *Active-Low* (0 V = Liga), modulação TPO (30 s) |
| **Relé 2 — Ventoinha Interna** | `GP16` | Saída Digital | *Active-Low* (0 V = Liga), ativa no ciclo ou com T_bloco > 45 °C |
| **Relé 3 — Exaustor** | `GP19` | Saída Digital | *Active-Low* (0 V = Liga), malha cascata temperatura + umidade |
| **Termistor NTC (Bloco)** | `GP26` (`ADC0`) | Entrada Analógica | ADC 12 bits (0–4095), V_ref = 3,3 V, R_ref = 14,7 kΩ |
| **Display OLED SSD1306** | `GP4` (SDA) / `GP5` (SCL) | `I2C0` (100 kHz) | Endereço `0x3C`, *pull-ups* internos habilitados, framebuffer 1024 B |
| **Sensor HTU21D (Ar / UR)** | `GP6` (SDA) / `GP7` (SCL) | `I2C1` (25 kHz) | Endereço `0x40`, clock reduzido para alta imunidade a ruído em cabo |
| **Encoder Rotativo** | `GP15` (CLK) / `GP14` (DT) | Entrada + `IRQ_EDGE_FALL` | *Pull-up* interno, *debounce* de 40 ms, passo de ±1,0 °C |
| **Botão do Encoder** | `GP13` (BTN) | Entrada + `IRQ_EDGE_FALL/RISE` | Pulso curto (50–2999 ms) \| Pulso longo (≥ 3000 ms) |

---

## 4. Arquitetura de Software em Tempo Real (FreeRTOS)

O firmware utiliza o **FreeRTOS v11.2.0** em configuração *single-core* determinística (`configNUMBER_OF_CORES = 1`, *tick* de 1 ms a 125 MHz, alocador `heap_4` com 32 KB reservados). O compartilhamento de variáveis de estado entre tarefas e rotinas de interrupção é protegido por seções críticas de hardware (`critical_section_t` do Pico SDK).

```text
+-----------------------------------------------------------------------------------+
|                            KERNEL FREERTOS (Tick = 1 ms)                          |
+-------------------+-------------------+-------------------+-----------------------+
|   vTaskControle   |   vTaskSensores   |   vTaskAmbiente   |     vTaskIHMSerial    |
|  Período: 200 ms  |  Período: 25 ms   | Período: 1000 ms  |    Período: 400 ms    |
|  Prioridade: 4    |  Prioridade: 3    |  Prioridade: 2    |     Prioridade: 1     |
+---------+---------+---------+---------+---------+---------+-----------+-----------+
          |                   |                   |                     |
          v                   v                   v                     v
   [ADC0 + PID/TPO]    [I2C1 FSM HTU21D]   [Exaustor + Edge ML]  [I2C0 OLED + USB]
   [Watchdog Feed ]    [CRC-8 + Recovery]  [Cronômetro Ciclo  ]  [Painel / CLI   ]
```

| Tarefa | Período | Prioridade | Stack | Atribuições Detalhadas |
| :--- | :---: | :---: | :---: | :--- |
| `vTaskControle` | `200 ms` | `4` (Máxima) | `768 words` | Aquisição filtrada do NTC, verificação das barreiras críticas de temperatura, cálculo do PID, modulação TPO dos relés, controle da ventoinha interna e renovação do *watchdog* de hardware. |
| `vTaskSensores` | `25 ms` | `3` (Alta) | `512 words` | Máquina de estados assíncrona (`ST_IDLE`, `ST_AGUARDA_TEMP`, `ST_AGUARDA_UMID`, `ST_AGUARDA_RESET`) do HTU21D via `I2C1` sem chamadas bloqueantes (`sleep_ms`), verificação CRC-8 e recuperação automática de barramento. |
| `vTaskAmbiente` | `1000 ms` | `2` (Média) | `768 words` | Contagem exata do tempo ativo de secagem, lógica de habilitação térmica + histerese do exaustor e extração de *features* para os modelos de IA. |
| `vTaskIHMSerial` | `400 ms` | `1` (Baixa) | `768 words` | Atualização do display OLED via `I2C0`, processamento não bloqueante de comandos recebidos pela USB Serial e exibição periódica do painel diagnóstico em tempo real. |

---

## 5. Modelagem Matemática, Controle e Aquisição

### 5.1. Aquisição Analógica e Equação Beta (Termistor NTC)
Para eliminar ruídos impulsivos gerados pelo chaveamento de cargas indutivas/resistivas, cada leitura do NTC passa por um **pipeline de filtragem digital em dois estágios**:
1. **Filtro Não-Linear de Mediana (janela N = 5):** Ordena 5 conversões consecutivas do ADC e descarta os extremos, eliminando *spikes* elétricos pontuais.
2. **Filtro Passa-Baixas Exponencial (EMA):** Suaviza a transição térmica com fator de ponderação igual a 0,25:

$$V_{\text{filt}}[k] = 0,25 \cdot V_{\text{med}}[k] + 0,75 \cdot V_{\text{filt}}[k-1]$$

A resistência instantânea do termistor é obtida pelo divisor de tensão e convertida em temperatura absoluta via modelo de Steinhart-Hart simplificado:

$$R_{\text{NTC}} = R_{\text{ref}} \cdot \frac{V_{\text{filt}}}{V_{\text{CC}} - V_{\text{filt}}}$$

$$T_{\text{bloco}} = \left( \frac{1}{T_0} + \frac{1}{\beta} \ln\left(\frac{R_{\text{NTC}}}{R_0}\right) \right)^{-1} - 273,15$$

### 5.2. Controlador PID com Rampa Contínua e Anti-Windup
O controlador opera com período de amostragem de 0,2 s sobre o erro térmico do ar:
* **Regime de Aquecimento Rápido (erro maior que 3,0 °C):** O termo integral é mantido em zero e a saída é saturada em 100%, acelerando a subida térmica inicial sem acúmulo de erro (*windup*).
* **Regime Linear (erro menor ou igual a 3,0 °C):** Atua a lei de controle PID com ganho proporcional de 22,0, ganho integral de 0,08 e ganho derivativo de 4,0, acompanhado de filtro passa-baixas de primeira ordem no termo derivativo e saturação dinâmica do integrador.

### 5.3. Modulação Proporcional no Tempo (TPO)
A potência contínua calculada pelo PID (entre 0 e 100) é convertida em estado discreto do relé dentro de uma janela fixa de **30 segundos**, respeitando um pulso mínimo de comutação de **3 segundos** (10% da janela) para preservar os contatos mecânicos:

* **Potência abaixo de 10%:** Relé permanece desligado (**OFF**) durante toda a janela.
* **Potência entre 10% e 90%:** Relé permanece ligado (**ON**) pelo tempo proporcional `t_on = (u / 100) * 30 s` e desligado no restante da janela.
* **Potência acima de 90%:** Relé permanece ligado (**ON**) continuamente durante toda a janela, evitando pulsos de desligamento inferiores a 3 segundos.

### 5.4. Controle de Exaustão por Trava Térmica e Histerese
O exaustor (`GP19`) só é autorizado a operar após o ar atingir o limiar térmico calculado como `Setpoint - 5,0 °C` (limitado entre 35,0 °C e 45,0 °C), com histerese térmica de 2,0 °C. Uma vez liberado, o acionamento segue malha de histerese higrométrica:
* **Liga Exaustor:** Umidade relativa acima de **35,0%**
* **Desliga Exaustor:** Umidade relativa abaixo de **25,0%**

---

## 6. Inteligência Artificial Embarcada (Edge ML)

O módulo `inteligencia_artificial.c` executa **inferência puramente informativa** (sem autoridade de atuação sobre relés), operando inteiramente em memória estática pré-alocada. A cada **10 s**, uma janela deslizante de amostras extrai um vetor de **5 variáveis físicas**:

| Índice | Variável | Unidade | Significado Físico no Processo |
| :---: | :--- | :---: | :--- |
| 0 | `ur` | % | Umidade relativa instantânea no interior da câmara |
| 1 | `dur` | %/min | Taxa de variação da umidade na janela deslizante |
| 2 | `t_ar` | °C | Temperatura atual do ar ao redor do carretel |
| 3 | `t_bloco` | °C | Temperatura atual do bloco dissipador de alumínio |
| 4 | `elapsed_min` | min | Tempo total decorrido desde o início do ciclo ativo |

Cada característica é padronizada via *z-score* antes de alimentar simultaneamente dois modelos:

$$z_i = \frac{x_i - \mu_i}{\sigma_i}$$

### Modelo A — Regressão Linear (Estimativa de Tempo Restante)
Estima o tempo remanescente em minutos, limitado ao intervalo de 1 a 360 min e acompanhado de banda de incerteza configurável:

$$\hat{y} = b + \sum_{i=0}^{4} w_i \cdot z_i$$

### Modelo B — Classificador Logístico (Detecção Travada de Filamento Seco)
Calcula a probabilidade posterior de o polímero ter atingido equilíbrio higroscópico:

$$z = b_{\text{cls}} + \sum_{i=0}^{4} w_{\text{cls},i} \cdot z_i$$

$$p_{\text{seco}} = \frac{1}{1 + e^{-z}}$$

Para evitar oscilações visuais (*chattering* de status), o diagnóstico `FILAMENTO SECO` só é confirmado quando a probabilidade permanece maior ou igual a **0,995** por **3 amostragens consecutivas** após o tempo mínimo de estabilização, travando o estado e zerando o tempo restante até o encerramento manual do ciclo.

---

## 7. Segurança Funcional e Tolerância a Falhas

1. **Watchdog Timer de Hardware (2000 ms):** Habilitado via `watchdog_enable(2000, 1)` e alimentado exclusivamente no início de cada ciclo da tarefa crítica `vTaskControle`. Qualquer travamento de CPU ou *deadlock* reinicia o RP2040 em até 2 s, retornando todos os relés ao estado desligado no *boot*.
2. **Teto Operacional do Bloco (80,0 °C):** Se o bloco aquecedor atingir 80 °C durante a rampa de aquecimento, o TPO do aquecedor é temporariamente pausado até o bloco resfriar para 77 °C (histerese de 3 °C), mantendo a ventoinha de circulação em 100%.
3. **Intertravamento Crítico Permanente (*Latch* de Erro):** Desliga imediatamente o aquecedor, força ventilação de resfriamento e bloqueia novos ciclos até que o bloco resfrie abaixo de 55 °C e o operador execute um *reset* manual (segurar botão por 3 s ou comando serial `reset`):
   * **Erro Código 1:** Temperatura do bloco maior que 90,0 °C ou menor que -10,0 °C (sobretemperatura ou ruptura/curto-circuito no sensor NTC).
   * **Erro Código 2:** Temperatura do ar maior que 72,0 °C (sobretemperatura na câmara do filamento).
4. **Autorrecuperação de Barramento I²C (*Bus Recovery*):** Após 2 falhas consecutivas de ACK ou CRC-8 no HTU21D, o driver desabilita o periférico `I2C1`, assume controle manual dos pinos como GPIO, gera **9 pulsos de clock em `SCL`** seguidos de condição de **STOP** para liberar eventual travamento de linha `SDA` pelo escravo, reinicializa o barramento e envia `CMD_SOFT_RESET (0xFE)`.
5. **Degradação Graciosa (*Sensor Fallback*):** Caso o HTU21D fique mais de 6 s sem amostra válida, o sistema não aborta o ciclo; a malha de controle comuta automaticamente para regulação conservadora pelo sensor do bloco (55,0 °C) até o restabelecimento da comunicação I²C.

---

## 8. Estrutura do Repositório

```text
estufa-filamentos-rp2040-rtos/
├── firmware/
│   ├── CMakeLists.txt               # Script de build (Pico SDK 2.2.0 + FreeRTOS-Kernel)
│   ├── FreeRTOSConfig.h             # Configuração determinística do kernel FreeRTOS
│   ├── main.c                       # Criação das tarefas, intertravamentos e painel USB
│   ├── controle_pid_cascata.c/.h    # Controlador PID, rampa anti-windup e modulador TPO
│   ├── sensor_temperatura_ntc.c/.h  # Leitura ADC0 com filtro mediana-5 + EMA e eq. Beta
│   ├── sensor_umidade_htu21d.c/.h   # Driver I2C1 assíncrono com CRC-8 e bus recovery
│   ├── interface_ihm_oled.c/.h      # Máquina de estados da UI, presets e IRQs do encoder
│   ├── display_oled_ssd1306.c/.h    # Driver gráfico framebuffer 1024 bytes (I2C0)
│   ├── inteligencia_artificial.c/.h # Extração de features e inferência Edge ML
│   └── modelo_secagem.h             # Parâmetros de normalização e pesos dos modelos
├── .gitignore                       # Exclusão de diretórios build/ e dependências locais
└── README.md                        # Documentação técnica completa do projeto
```

---

## 9. Interface de Operação e Telemetria USB

### Operação Local (Encoder Rotativo + OLED)
* **Rotação (Tela Principal):** Ajusta continuamente o *setpoint* térmico entre **25 °C** e **75 °C** (passo de 1 °C).
* **Clique Curto (< 3 s):** Inicia ou interrompe imediatamente o ciclo de secagem.
* **Clique Longo (≥ 3 s):** Abre o menu de *presets* rápidos (**PLA 45 °C**, **PETG 55 °C**, **NYLON 65 °C**) ou limpa um intertravamento de erro após o bloco resfriar abaixo de 55 °C.

### Console Diagnóstico e Comandos USB Serial (115200 bps)
Ao conectar um monitor serial (115200 bps, terminação `\n`), o firmware exibe um painel estruturado atualizado a cada 1,2 s com temperaturas, umidade, barra de potência PID, contagem de ciclos de relé e previsão da IA, aceitando os seguintes comandos em tempo real:

| Comando | Parâmetro | Ação Executada |
| :--- | :---: | :--- |
| `ligar` | — | Inicia o ciclo de aquecimento e secagem (bloqueado se houver erro crítico ativo). |
| `desligar` | — | Desativa o aquecedor e coloca o sistema em repouso. |
| `sp <valor>` | `25.0` a `75.0` | Define qualquer *setpoint* contínuo em graus Celsius (ex.: `sp 52.5`). |
| `reset` | — | Limpa o *latch* de erro crítico quando a temperatura do bloco estiver abaixo de 55,0 °C. |

---

## 10. Autores

Projeto desenvolvido pelos graduandos em **Engenharia de Controle e Automação** do **Instituto Mauá de Tecnologia (IMT)**:

| Integrante | RA |
| :--- | :---: |
| **João Lourenço Medeiros Martins** | `22.00369-0` |
| **Nicolas Lemos Nunes Tamashiro** | `22.00728-8` |
| **Theo Franchin Peres** | `22.01094-7` |
| **Vinicius Filgueiras dos Santos** | `23.95007-2` |
