// Painel Brasília v2: tudo o que você pode querer ajustar fica aqui.
#pragma once

// ---------------- Bluetooth (Speeduino) ----------------
#define NOME_BT "Painel Brasa"
// Endereço MAC do módulo Bluetooth da Speeduino
static uint8_t MAC_SPEEDUINO[6] = {0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};
#define TEMPO_SEM_DADOS_MS     1000  // sem pacote por esse tempo = "sem comunicação com a ECU"
#define TIMEOUT_PEDIDO_MS       300  // pediu 'A' e não veio resposta: pede de novo
#define ESPERA_PACOTE_MS         60  // depois do 'A' de resposta, espera o resto do pacote
#define RECONECTAR_A_CADA_MS   3000
#define WDT_SEGUNDOS              5  // loop parado por esse tempo = o ESP32 reinicia sozinho
#define SILENCIO_MS              25  // linha quieta por esse tempo antes de um novo pedido

// ---------------- Pacote do comando 'A' ----------------
// Layout antigo (o mesmo que o firmware atual usa). Se a sua Speeduino for de outra versão,
// confira os índices na documentação do comando 'A' (secondary serial / logger).
#define PK_TAM        120   // bytes depois do 'A'
#define PK_ENGINE       2   // campo de bits: 0 = motor funcionando
#define PK_SYNC_PERDAS  3   // contador de perdas de sincronismo
#define PK_MAP          4   // 2 bytes, kPa
#define PK_IAT          6   // +40
#define PK_CLT          7   // +40 (sensor colado no cabeçote)
#define PK_BAT          9   // x10
#define PK_AFR         10   // x10
#define PK_RPM         14   // 2 bytes
#define PK_STATUS2     31   // 0 launch, 2 corte de giro, 3 flat shift, 4 corte de turbo, 5 erro, 7 sync
#define PK_BARO        40   // kPa
#define PK_T_OLEO      41   // 2 bytes, °C (entrada auxiliar 0; confira na sua configuração)
#define PK_STATUS3     83   // bit 2 = segundo mapa de combustível ativo (chave em ECO)
#define PK_P_COMB     106   // psi
#define PK_P_OLEO     107   // psi
#define AFR_ESTEQ     14.7f

// ---------------- Limites dos avisos ----------------
#define LIM_P_OLEO_ATENCAO    1.5f   // bar, só acima de RPM_P_OLEO_ATENCAO
#define RPM_P_OLEO_ATENCAO   2500
#define LIM_P_OLEO_CRITICO    1.0f   // bar, com o motor ligado
#define LIM_COMB_ATENCAO      2.6f   // bar de diferença (combustível - turbo)
#define LIM_COMB_CRITICO      2.2f
#define LIM_TURBO_ATENCAO     1.35f  // bar
#define LIM_TURBO_CRITICO     1.60f
#define LIM_CAB_ATENCAO      190     // °C
#define LIM_CAB_CRITICO      215
#define LIM_T_OLEO_ATENCAO   120
#define LIM_T_OLEO_CRITICO   135
#define LIM_LAMBDA_ATENCAO    0.90f  // só com turbo acima de LIM_LAMBDA_TURBO
#define LIM_LAMBDA_CRITICO    1.00f
#define LIM_LAMBDA_TURBO      0.20f
#define LIM_BAT_BAIXA        12.0f
#define LIM_BAT_ALTA         15.2f
#define LIM_AR_ATENCAO        60
#define MOTOR_LIGADO_MS     3000     // pressões só são vigiadas depois disso com o motor girando

// ---------------- Tempos (ms) ----------------
#define T_ENTRA_ATENCAO   800
#define T_ENTRA_CRITICO   300
#define T_SAI_AVISO      1500
#define T_ACIONAMENTO    5000   // faixa de mapa ECO/SPORT, launch
#define T_ECU_CONECTADA  2000
#define T_FAIXA_ANIM      180   // faixa entrando ou saindo
#define T_PISCA_ENTRADA  2000   // luz-espia pisca ao acender
#define T_PICO_TURBO     2500
#define FILTRO_MS         120   // suavização dos ponteiros
#define QUADRO_MS          33   // ~30 quadros por segundo no máximo

// ---------------- LEDs do shift light ----------------
#define LED_PIN    22
#define NUM_LEDS    5
#define RPM_LED1 4500   // pontas verdes
#define RPM_LED2 5000   // + laranjas
#define RPM_SHIFT 5500  // todos vermelhos
#define BRILHO_LED_CRITICO 128  // 0-255: alerta crítico pisca junto com a tela a 50%

// ---------------- Desenho ----------------
// Buffer de desenho: 480 x LINHAS_BUFFER pixels de 16 bits (32 linhas = 30 KB de RAM)
#define LINHAS_BUFFER 32
