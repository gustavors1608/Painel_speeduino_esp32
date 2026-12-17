#include "Arduino.h"
#include <TFT_eSPI.h>
#include <FastLED.h>
#include "BluetoothSerial.h"

// Verifica se o Bluetooth está disponível
#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
 #error Bluetooth não está habilitado! Execute `make menuconfig` para habilitá-lo
#endif

BluetoothSerial SerialBT;


uint8_t endereco_mac_speeduino[6] ={0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};


TFT_eSPI tft = TFT_eSPI();



#define rpm_shift 5500
#define rpm_max 6000
#define NOME_BT "Painel Brasa"


uint16_t rpm = 0;// 5000 rpm( so colocar 2 zero apos o valor)
uint16_t lps = 1000; //loops por segundo
uint8_t map_kpa = 100;//kpa
uint8_t engine_stt = 5;
uint8_t t_ar = 0;
uint8_t t_oleo = 0;
int8_t ponto_ign =15;
float p_oleo = 0.0;//bar
float dwell = 0.0;
volatile bool sinc_stt = 0; //motor sincronizado

bool flag26ms = 0;
bool flag200ms = 0;
bool flag1s = 0;

//leds shift
#define LED_PIN    22
#define NUM_LEDS    5
#define LED_TYPE    WS2811
#define COLOR_ORDER GRB
CRGB leds[NUM_LEDS];

//speeduino
#define BYTES_TO_READ 106 //bytes pra ler da serial
#define PEDIDO_TIMEOUT 300//ms
uint8_t speedyResponse[106]; //The data buffer for the Serial data. This is longer than needed, just in case


#define ENGINE_RUN      0   // Engine running
#define ENGINE_CRANK    1   // PARTIDA
#define ENGINE_ASE      2   // ACABOU DE LIGAR (ASE)
#define ENGINE_WARMUP   3   // AQUECENDO
#define ENGINE_MAPACC   6   // MAP acceleration mode
#define ENGINE_MAPDCC   7   // MAP deceleration mode

#define	BLACK   0x0000
#define	RED     0xF800
#define	GREEN   0x07E0
#define YELLOW  0xFFE0
#define WHITE   0xFFFF
#define ORANGE  0xfd20

#define altura_linha_1_titulo 22 //linha do rpm
#define altura_linha_2_titulo 38
#define altura_linha_3_titulo 54
#define altura_linha_4_titulo 70
#define altura_linha_5_titulo 86

#define altura_linha_1_desc 27
#define altura_linha_2_desc 44
#define altura_linha_3_desc 53


#define largura 480
#define altura 320

#define porL(x)  (x*largura)/100 //converter porcentagem pra pixel
#define porA(x)  (x*altura)/100


void setup(void);
void loop(void);
void init_frame();
void frame_conexao();
bool buscar_dados();
void processData();
void write_display();
void func_timer();
void shiftlight();


void func_timer() {
  static byte loop26ms =0;
  static byte loop200ms =0;
  static int  loop1s =0;

  loop26ms++;
  loop200ms++;
  loop1s++;

  //30Hz loop
  if (loop26ms >= 26){
    loop26ms = 0;
    flag26ms = 1;
  }
  //5hz loop
  if (loop200ms >= 200){
    loop200ms = 0;
    flag200ms = 1;
  }
  if(loop1s >= 1000){
    loop1s=0;
    flag1s = 1;
  }
}



void setup(void) {
 
    Serial.begin(115200);
    tft.init();
    tft.setRotation(1); 

    //tela de inicializacao
    init_frame();
    frame_conexao();         //mostra a tela de conexao

    FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS).setCorrection( TypicalLEDStrip );

    SerialBT.begin(NOME_BT, true);

    if(!SerialBT.connect(endereco_mac_speeduino)){
      while (!SerialBT.connected(10000)){
        tft.print("Erro na conexão BT!..");
      }
    }
   
   
    init_frame();
    
}



void loop() {

  static uint32_t last_millis_timer = 0;

  // Se 1ms se passou desde a última vez
  if ((millis() - last_millis_timer) >= 1) {
    func_timer();
    last_millis_timer = millis();
  }
    
  //buscar_dados(); //nucleo 1
 
  write_display(); // nucleo zero
    
}

void shiftlight(){
  tft.fillRect (0,0,largura,altura,YELLOW); 
  tft.setCursor(porL(33), porA(47)); 
  tft.setTextColor(BLACK); 
  tft.setTextSize(5);
  tft.print("SHIFT");
}

void init_frame(){
  tft.fillScreen(BLACK);

  tft.drawFastHLine(0,porA(20), largura, RED);
  tft.drawFastVLine(porL(50),porA(20), altura, RED);
    
  tft.drawFastHLine(porL(50),porA(69), porL(50), RED);

  //rpm
  tft.setTextColor(RED);

  tft.setCursor(porL(15), porA(15)); 
  tft.setTextSize(1);
  tft.print("1");

  tft.setCursor(porL(32), porA(15)); 
  tft.print("2");

  tft.setCursor(porL(49), porA(15)); 
  tft.print("3");

  tft.setCursor(porL(66), porA(15)); 
  tft.print("4");

  tft.setCursor(porL(83), porA(15)); 
  tft.print("5");


  tft.setTextSize(2);
  tft.setTextColor(WHITE);

  tft.setCursor(0, porA(altura_linha_1_titulo)); 
  tft.print("RPM");

  tft.setCursor(0, porA(altura_linha_2_titulo)); 
  tft.print("Map");

  tft.setCursor(porL(41), porA(altura_linha_2_desc));
  tft.print("kpa");

  tft.setCursor(0, porA(altura_linha_3_titulo)); 
  tft.print("Ign. ");

  tft.setCursor(0, porA(altura_linha_4_titulo)); 
  tft.print("T. Air");

  tft.setCursor(0, porA(altura_linha_5_titulo)); 
  tft.print("T. Oil");

  tft.setCursor(porL(53), porA(altura_linha_1_titulo)); 
  tft.print("P. Oil");

  tft.setCursor(porL(92), porA(altura_linha_1_desc));
  tft.print("bar");

  tft.setCursor(porL(53), porA(altura_linha_2_titulo)); 
  tft.print("Dwell");

  tft.setCursor(porL(92), porA(altura_linha_2_desc));
  tft.print("ms");

  tft.setCursor(porL(53), porA(altura_linha_3_titulo)); 
  tft.print("Lps");
    
  tft.setCursor(porL(41) , porA(altura_linha_4_titulo));
  tft.setTextSize(2);
  tft.print("o");
  tft.setTextSize(5);
  tft.print("C");
  
  tft.setCursor(porL(41) , porA(altura_linha_5_titulo));
  tft.setTextSize(2);
  tft.print("o");
  tft.setTextSize(5);
  tft.print("C");


}

void  set_leds(byte estagio){
  switch (estagio){
    case 0:
        FastLED.clear();
      break;
    case 1://das pontas verdes 50%
        FastLED.setBrightness(50);
        leds[0] = CRGB(0, 255, 0); // verde
        leds[4] = CRGB(0, 255, 0); // verde
      break;
    case 2://2 centrais laranja 75%
        FastLED.setBrightness(75);
        leds[1] = CRGB(255, 165, 0); // laranja
        leds[3] = CRGB(255, 165, 0); // laranja

        leds[0] = CRGB(0, 255, 0); // verde
        leds[4] = CRGB(0, 255, 0); // verde
      break;
    case 3://todos vermelhos 100%
        FastLED.setBrightness(100);
        fill_solid(leds, NUM_LEDS, CRGB(255, 0, 0));
      break;
  }
  FastLED.show();
}

void frame_conexao(){
    tft.fillRect (0,porA(40),largura,porA(20),WHITE); 

    tft.setCursor(porL(15), porA(47)); 
    tft.setTextColor(BLACK); 
    tft.setTextSize(3);
    tft.print("Conectando com a ECU...");
}


void write_display(){

        tft.setTextColor(WHITE,BLACK);
        if(flag26ms == true){
            flag26ms = false;

            rpm += 100;
            if(rpm > 6000)rpm=0;

            if(rpm > rpm_shift){
              shiftlight();
              set_leds(3);// todos vermelho
              delay(3);
              flag200ms = true;
              flag1s = true;
              init_frame();
              return;
            }else if (rpm > (rpm_shift*0.75)){
              set_leds(2);//segundo dos lados laranja + anterior
            }else if(rpm>(rpm_shift/2)){
              set_leds(1);//das pontas verde
            }

            //set rpm
            tft.setCursor(porL(19), porA(altura_linha_1_titulo));
            tft.setTextSize(5);

            tft.print((rpm<1000? " "+String(rpm):rpm));

            //ideia, imprimir somente o quadrado do rpm atual
            #define partes 48
            #define n_50_partes 24
            #define n_75_partes 36
            #define largura_elemento largura/partes
            byte n_elementos = map(rpm,0,rpm_max, 0,partes);

            static uint32_t color = 0;
            int comeco_bg_black = (n_elementos * largura_elemento) + largura_elemento ;
            int lagura_bg_black = largura -  comeco_bg_black;
            tft.fillRect(comeco_bg_black, 0, lagura_bg_black, porA(13), BLACK);
    
            for (byte i = 0; i <= n_elementos; i++){
              if(i >  n_75_partes)color = RED; //75%
              else if(i <  n_50_partes)color = GREEN;//< 50%
              else color = ORANGE ;//> 50% e < 75%

              tft.fillRect(largura_elemento*i, 0,largura_elemento-2 , porA(13), color);
            }
            
        }

        if(flag200ms == true){
            flag200ms = false;

            set_leds(0);// desliga os leds que estiverem acesos

            tft.setTextColor(WHITE,BLACK);
            tft.setTextSize(5);
            //set map
            tft.setCursor(porL(19), porA(altura_linha_2_titulo));
            tft.print(map_kpa);

            
            //dwell
            tft.setCursor(porL(71), porA(altura_linha_2_titulo));
            tft.print(dwell,1);

            //pressao oleo
            tft.setCursor(porL(71), porA(altura_linha_1_titulo));
            tft.print(p_oleo,1);

            //ponto ign
            tft.setCursor(porL(19), porA(altura_linha_3_titulo));
            tft.print(ponto_ign);
            tft.setTextSize(2);
            tft.setCursor((ponto_ign < 0? porL(39):porL(33)) , porA(altura_linha_3_desc));
            tft.print("o");



            tft.setTextSize(3);
            tft.setTextColor(BLACK);
            tft.setCursor(porL(66), porA(90));
            if(sinc_stt){
                tft.fillRect (porL(51),porA(87),porL(50),porA(19),GREEN); 
            }else{
                tft.fillRect (porL(51),porA(87),porL(50),porA(19),RED);
            }

            tft.print("Sync.");  
        }
        
        if(flag1s == true){
            flag1s = false;

            tft.setTextColor(WHITE,BLACK);

            tft.setTextSize(3);
            tft.setCursor(porL(57), porA(75));

            switch (engine_stt) {
                case ENGINE_RUN:
                    tft.print("  Ligado   ");
                    break;  
                case ENGINE_CRANK:
                    tft.print("  Partida  ");
                    break;
                case ENGINE_ASE:
                    tft.print("Pos-Partida");  
                    break;
                case ENGINE_WARMUP:
                    tft.print("Aquecendo  ");
                    break;
                case ENGINE_MAPACC:
                    tft.print("Acelerando ");
                    break;
                case ENGINE_MAPDCC:
                    tft.print("Desacelera.");
                    break;
                default:
                    tft.print("---------- ");  // Mensagem padrão para estados desconhecidos
            }
            //lps
            tft.setTextSize(5);

            tft.setCursor(porL(71), porA(altura_linha_3_titulo)); 
            tft.print(lps);

            tft.setCursor(porL(19), porA(altura_linha_4_titulo));
            tft.print(t_ar);

            tft.setCursor(porL(19), porA(altura_linha_5_titulo));
            tft.print(t_oleo);
        
        }

}


void clearRX() {
  while(SerialBT.available()) SerialBT.read();
}
 

bool buscar_dados() {
  static uint32_t millis_envio_pedido = 0;
  static bool pedido_enviado = false;
  bool received = false;  
  if(pedido_enviado && SerialBT.available()) {//se foi feito um pedido, e tem dados pra ler
    if(SerialBT.read() == 'A') {// e é os dados que foram pedidos, entao leia
      uint8_t bytesRead = SerialBT.readBytes(speedyResponse, BYTES_TO_READ);
      if(bytesRead != BYTES_TO_READ) {
        processData();
        received = true;
        clearRX();
      } else {
        processData();
        received = true;
      }
      pedido_enviado = false;
    } else SerialBT.read();
  } else if(!pedido_enviado) {//se ainda nao enviou um pedido, entoa faz
    SerialBT.write('A');
    pedido_enviado = true;
    millis_envio_pedido = millis();
  } else if(pedido_enviado && ((millis() - millis_envio_pedido) > PEDIDO_TIMEOUT)) {//se pediu mas  demorou muito para responder, cancela o pedido e faz novamente
    pedido_enviado = false;
  }

  return received;
}


void processData() {  // necessary conversion for the data before sending to screen


  rpm = ((speedyResponse [15] << 8) | (speedyResponse [14])); // rpm low & high (Int) TBD: probaply no need to split high and low bytes etc. this could be all simpler
  map_kpa = ((speedyResponse [5] << 8) | (speedyResponse [4]));
  t_ar = speedyResponse[6];
  t_oleo = speedyResponse[7];
  ponto_ign = speedyResponse[23];
  p_oleo = speedyResponse[106];
  dwell = ((speedyResponse [90] << 8) | (speedyResponse [89]))/10;

  lps = ((speedyResponse [26] << 8) | (speedyResponse [25]));//loops por segundo
  engine_stt = speedyResponse[2];
  sinc_stt = (speedyResponse[83] == 4? true:false);

//syncLossCounter 3
//status3 83, se for igual a 4, tem sincronizacao primaria acontecendo, testar pois ta dificl confirmar
//currentStatus.engine 2
}
