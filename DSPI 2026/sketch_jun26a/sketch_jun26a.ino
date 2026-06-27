// ============================================================
//  SISTEMA DE BLENDING - VERSÃO COM LOGS
//  PARA DIAGNOSTICAR O AUTO TUNE
// ============================================================

// --- PINOS DO MOTOR DE PASSO ---
#define IN1 8
#define IN2 9
#define IN3 10
#define IN4 11

// --- PINOS DOS FINS DE CURSO ---
#define SENSOR_INICIO 2
#define SENSOR_FIM 3

// --- CONFIGURAÇÃO DO SENSOR A LASER ---
#define PINO_LASER_FOCO A0
#define LIMITE_SOMBRA 800
#define LIMITE_LUZ 300

// --- CONFIGURAÇÃO FÍSICA ---
#define PASSOS_ABERTURA_TOTAL 1100
#define PASSOS_MEIO_ABERTURA 550
#define TEMPO_ENTRE_PASSOS 5000

// --- CONSTANTES ---
const float FATOR_K = 0.00015;
const float GRANULOMETRIA_FIXA = 10.0;
const unsigned long INTERVALO_STATUS = 500;

// --- MODOS DE OPERAÇÃO ---
enum ModoOperacao {
  MODO_MANUAL,
  MODO_AUTOMATICO,
  MODO_FECHANDO
};

// --- VARIÁVEIS GLOBAIS ---
float tamanhoAtual = 1.0;
float alvoGranulometria = 5.0;
ModoOperacao modoAtual = MODO_MANUAL;

int posicAlvoMotor = 0;      // POSIÇÃO DESEJADA (DEVERIA SER 687)
int posicaoValvula = 0;      // POSIÇÃO ATUAL
int indicePasso = 0;

unsigned long ultimoStatus = 0;
unsigned long ultimoPasso = 0;
unsigned long tempoInicioSombra = 0;
bool emSombra = false;

String cmdBuffer = "";

bool manualAbrindo = false;
bool manualFechando = false;
bool fechandoForcado = false;
int passosFechados = 0;
bool autoTuneAtivo = false;
int posicaoCalculada = 0;

// --- MATRIZ PARA PASSO COMPLETO ---
const int passosSequencia[4][4] = {
  {1, 0, 0, 0},  // Fase 0
  {0, 1, 0, 0},  // Fase 1
  {0, 0, 1, 0},  // Fase 2
  {0, 0, 0, 1}   // Fase 3
};

// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(9600);
  delay(2000);

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  pinMode(SENSOR_INICIO, INPUT_PULLUP);
  pinMode(SENSOR_FIM, INPUT_PULLUP);
  pinMode(PINO_LASER_FOCO, INPUT);

  Serial.println("================================================");
  Serial.println("🚀 SISTEMA DE BLENDING - VERSÃO COM LOGS");
  Serial.println("================================================");
  Serial.println("📐 FÓRMULA: P = 550 × (10 - G_alvo) / (G_alvo - G_sensor)");
  Serial.println("================================================");
  
  // --- HOMING - FECHA A VÁLVULA ---
  Serial.println("[ARDUINO] Homing - fechando válvula...");
  int limitePassosHoming = 0;
  while (digitalRead(SENSOR_FIM) == HIGH && limitePassosHoming < 5000) {
    indicePasso++;
    if (indicePasso > 3) indicePasso = 0;
    aplicarPasso(indicePasso);
    posicaoValvula++;
    delay(8);
    limitePassosHoming++;
  }

  desligarBobinas();
  posicaoValvula = 0;
  posicAlvoMotor = 0;
  posicaoCalculada = 0;
  modoAtual = MODO_MANUAL;
  autoTuneAtivo = false;

  Serial.println("[ARDUINO] ✅ Sistema pronto!");
  Serial.println("[ARDUINO] Válvula fechada (posição 0)");
  Serial.println("================================================");
}

// ============================================================
//  APLICA O PASSO NOS PINOS
// ============================================================
void aplicarPasso(int fase) {
  digitalWrite(IN1, passosSequencia[fase][0]);
  digitalWrite(IN2, passosSequencia[fase][1]);
  digitalWrite(IN3, passosSequencia[fase][2]);
  digitalWrite(IN4, passosSequencia[fase][3]);
}

// ============================================================
//  LOOP PRINCIPAL
// ============================================================
void loop() {
  processarComandosSerial();
  lerSensorLaser();
  controlarMotor();
  enviarStatus();
}

// ============================================================
//  PROCESSAMENTO DE COMANDOS
// ============================================================
void processarComandosSerial() {
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      if (cmdBuffer.length() > 0) {
        cmdBuffer.trim();
        cmdBuffer.toUpperCase();
        cmdBuffer.replace(",", ".");

        Serial.println("================================================");
        Serial.print("[COMANDO] ");
        Serial.println(cmdBuffer);

        // ==========================================================
        //  COMANDO: AUTO TUNE
        // ==========================================================
        if (cmdBuffer.startsWith("AUTO_TUNE:")) {
          String valorStr = cmdBuffer.substring(10);
          alvoGranulometria = valorStr.toFloat();

          if (alvoGranulometria < 1.0) alvoGranulometria = 1.0;
          if (alvoGranulometria > 10.0) alvoGranulometria = 10.0;

          Serial.println("----------------------------------------");
          Serial.print("[ARDUINO] 🎯 ALVO: ");
          Serial.println(alvoGranulometria);
          Serial.print("[ARDUINO] 📊 G_sensor: ");
          Serial.println(tamanhoAtual, 2);
          
          // ==========================================================
          //  CALCULA A POSIÇÃO
          // ==========================================================
          posicaoCalculada = calcularPosicao(alvoGranulometria, tamanhoAtual);
          
          // ==========================================================
          //  DEFINE O ALVO DO MOTOR
          // ==========================================================
          posicAlvoMotor = posicaoCalculada;
          
          Serial.println("----------------------------------------");
          Serial.print("[ARDUINO] 🎯 POSIÇÃO CALCULADA: ");
          Serial.print(posicaoCalculada);
          Serial.print(" passos (");
          Serial.print((float)posicaoCalculada / PASSOS_ABERTURA_TOTAL * 100, 1);
          Serial.println("%)");
          Serial.print("[ARDUINO] 🎯 posicAlvoMotor = ");
          Serial.println(posicAlvoMotor);
          Serial.println("----------------------------------------");
          
          // ==========================================================
          //  ATIVA O MODO AUTOMÁTICO
          // ==========================================================
          modoAtual = MODO_AUTOMATICO;
          autoTuneAtivo = true;
          fechandoForcado = false;
          manualAbrindo = false;
          manualFechando = false;
          
          Serial.println("[ARDUINO] ✅ MODO AUTOMÁTICO ATIVADO!");
          Serial.println("================================================");
        }

        // ==========================================================
        //  COMANDO: MANUAL ABRIR
        // ==========================================================
        else if (cmdBuffer == "MANUAL_ABRIR") {
          modoAtual = MODO_MANUAL;
          autoTuneAtivo = false;
          manualAbrindo = true;
          manualFechando = false;
          fechandoForcado = false;
          Serial.println("[ARDUINO] 🔓 ABRINDO (segure)");
        }

        // ==========================================================
        //  COMANDO: MANUAL FECHAR
        // ==========================================================
        else if (cmdBuffer == "MANUAL_FECHAR") {
          modoAtual = MODO_MANUAL;
          autoTuneAtivo = false;
          manualFechando = true;
          manualAbrindo = false;
          fechandoForcado = false;
          Serial.println("[ARDUINO] 🔒 FECHANDO (segure)");
        }

        // ==========================================================
        //  COMANDO: MANUAL PARAR
        // ==========================================================
        else if (cmdBuffer == "MANUAL_PARAR") {
          manualAbrindo = false;
          manualFechando = false;
          Serial.println("[ARDUINO] ⏹️ Parado");
        }

        // ==========================================================
        //  COMANDO: DESLIGAR (Cortar Fluxo)
        // ==========================================================
        else if (cmdBuffer == "DESLIGAR") {
          Serial.println("[ARDUINO] ⏹️ CORTANDO FLUXO!");
          modoAtual = MODO_FECHANDO;
          autoTuneAtivo = false;
          manualAbrindo = false;
          manualFechando = false;
          fechandoForcado = true;
          passosFechados = 0;
          posicaoCalculada = 0;
          posicAlvoMotor = 0;
        }

        // ==========================================================
        //  COMANDO: STATUS
        // ==========================================================
        else if (cmdBuffer == "STATUS") {
          Serial.println("================================================");
          Serial.println("[STATUS] DIAGNÓSTICO:");
          Serial.print("   posicaoValvula = ");
          Serial.println(posicaoValvula);
          Serial.print("   posicAlvoMotor = ");
          Serial.println(posicAlvoMotor);
          Serial.print("   posicaoCalculada = ");
          Serial.println(posicaoCalculada);
          Serial.print("   autoTuneAtivo = ");
          Serial.println(autoTuneAtivo ? "SIM" : "NÃO");
          Serial.print("   modo = ");
          if (modoAtual == MODO_MANUAL) Serial.println("MANUAL");
          else if (modoAtual == MODO_AUTOMATICO) Serial.println("AUTOMÁTICO");
          else if (modoAtual == MODO_FECHANDO) Serial.println("FECHANDO");
          Serial.print("   G_alvo = ");
          Serial.println(alvoGranulometria, 2);
          Serial.print("   G_sensor = ");
          Serial.println(tamanhoAtual, 2);
          Serial.print("   Sensor FIM = ");
          Serial.println(digitalRead(SENSOR_FIM) == LOW ? "ACIONADO" : "LIVRE");
          Serial.print("   Sensor INICIO = ");
          Serial.println(digitalRead(SENSOR_INICIO) == LOW ? "ACIONADO" : "LIVRE");
          Serial.println("================================================");
        }

        else {
          Serial.print("[ARDUINO] Ignorado: ");
          Serial.println(cmdBuffer);
        }
      }
      cmdBuffer = "";
    }
    else {
      if (cmdBuffer.length() < 30) {
        cmdBuffer += c;
      }
    }
  }
}

// ============================================================
//  CÁLCULO DA POSIÇÃO - COM LOGS DETALHADOS
// ============================================================
int calcularPosicao(float G_alvo, float G_sensor) {
  Serial.println("========================================");
  Serial.println("[CALCULO] INICIANDO...");
  Serial.print("   G_alvo = ");
  Serial.println(G_alvo, 2);
  Serial.print("   G_sensor = ");
  Serial.println(G_sensor, 2);
  
  // --- CASO 1: G_sensor >= G_alvo → FECHA ---
  if (G_sensor >= G_alvo) {
    Serial.println("   ⚠️ G_sensor >= G_alvo → FECHANDO!");
    Serial.println("========================================");
    return 0;
  }
  
  // --- CASO 2: DIVISOR MUITO PEQUENO → FECHA ---
  float divisor = G_alvo - G_sensor;
  Serial.print("   divisor = ");
  Serial.println(divisor, 4);
  
  if (abs(divisor) < 0.01) {
    Serial.println("   ⚠️ Divisor muito pequeno → FECHANDO!");
    Serial.println("========================================");
    return 0;
  }
  
  // --- CASO 3: CALCULA A POSIÇÃO ---
  float P = PASSOS_MEIO_ABERTURA * (GRANULOMETRIA_FIXA - G_alvo) / divisor;
  Serial.print("   P = 550 × (10 - ");
  Serial.print(G_alvo, 2);
  Serial.print(") / ");
  Serial.print(divisor, 4);
  Serial.print(" = ");
  Serial.println(P, 2);
  
  // --- CASO 4: SATURA A POSIÇÃO ---
  if (P < 0) {
    Serial.println("   ⚠️ P < 0 → SATURANDO PARA 0");
    P = 0;
  }
  if (P > PASSOS_ABERTURA_TOTAL) {
    Serial.println("   ⚠️ P > 1100 → SATURANDO PARA 1100");
    P = PASSOS_ABERTURA_TOTAL;
  }
  
  int posicaoFinal = (int)P;
  
  Serial.print("   ✅ Posição FINAL = ");
  Serial.print(posicaoFinal);
  Serial.print(" passos (");
  Serial.print((float)posicaoFinal / PASSOS_ABERTURA_TOTAL * 100, 1);
  Serial.println("%)");
  Serial.println("========================================");
  
  return posicaoFinal;
}

// ============================================================
//  LEITURA DO SENSOR LASER
// ============================================================
void lerSensorLaser() {
  int valorSensorAnalogico = analogRead(PINO_LASER_FOCO);

  if (valorSensorAnalogico > LIMITE_SOMBRA && !emSombra) {
    tempoInicioSombra = micros();
    emSombra = true;
  }

  if (valorSensorAnalogico < LIMITE_LUZ && emSombra) {
    unsigned long tempoSombra = micros() - tempoInicioSombra;
    emSombra = false;

    if (tempoSombra > 300) {
      float novoTamanho = 1.0 + (tempoSombra * FATOR_K);

      if (novoTamanho < 1.0) novoTamanho = 1.0;
      if (novoTamanho > 10.0) novoTamanho = 10.0;

      tamanhoAtual = novoTamanho;

      // SÓ RECALCULA SE ESTIVER EM MODO AUTOMÁTICO
      if (modoAtual == MODO_AUTOMATICO && autoTuneAtivo && !fechandoForcado) {
        int novaPosicao = calcularPosicao(alvoGranulometria, tamanhoAtual);
        
        // SÓ ATUALIZA SE A MUDANÇA FOR > 5 PASSOS
        if (abs(novaPosicao - posicaoCalculada) > 5) {
          posicaoCalculada = novaPosicao;
          posicAlvoMotor = posicaoCalculada;
          Serial.print("[ARDUINO] 🔄 POSIÇÃO ATUALIZADA: ");
          Serial.println(posicAlvoMotor);
        }
      }
    }
  }
}

// ============================================================
//  CONTROLE DO MOTOR - COM LOGS DE MOVIMENTO
// ============================================================
void controlarMotor() {
  bool fc_fechado = (digitalRead(SENSOR_FIM) == LOW);
  bool fc_aberto = (digitalRead(SENSOR_INICIO) == LOW);

  // ==========================================================
  //  LOG DE DIAGNÓSTICO A CADA SEGUNDO
  // ==========================================================
  static unsigned long ultimoLog = 0;
  if (millis() - ultimoLog > 1000) {
    ultimoLog = millis();
    Serial.println("----------------------------------------");
    Serial.print("[DEBUG] posicaoValvula = ");
    Serial.println(posicaoValvula);
    Serial.print("[DEBUG] posicAlvoMotor = ");
    Serial.println(posicAlvoMotor);
    Serial.print("[DEBUG] posicaoCalculada = ");
    Serial.println(posicaoCalculada);
    Serial.print("[DEBUG] autoTuneAtivo = ");
    Serial.println(autoTuneAtivo ? "SIM" : "NÃO");
    Serial.print("[DEBUG] modo = ");
    if (modoAtual == MODO_MANUAL) Serial.println("MANUAL");
    else if (modoAtual == MODO_AUTOMATICO) Serial.println("AUTOMÁTICO");
    else if (modoAtual == MODO_FECHANDO) Serial.println("FECHANDO");
    Serial.print("[DEBUG] fc_fechado = ");
    Serial.println(fc_fechado ? "1" : "0");
    Serial.print("[DEBUG] fc_aberto = ");
    Serial.println(fc_aberto ? "1" : "0");
    Serial.println("----------------------------------------");
  }

  // ==========================================================
  //  FECHAMENTO FORÇADO (Cortar Fluxo)
  // ==========================================================
  if (fechandoForcado) {
    posicAlvoMotor = 0;
    posicaoCalculada = 0;
    
    if (fc_fechado) {
      fechandoForcado = false;
      modoAtual = MODO_MANUAL;
      autoTuneAtivo = false;
      posicaoValvula = 0;
      posicAlvoMotor = 0;
      desligarBobinas();
      Serial.println("[ARDUINO] ✅ Válvula FECHADA!");
      return;
    }
    
    if (micros() - ultimoPasso >= TEMPO_ENTRE_PASSOS) {
      ultimoPasso = micros();
      indicePasso++;
      if (indicePasso > 3) indicePasso = 0;
      aplicarPasso(indicePasso);
      posicaoValvula++;
      passosFechados++;
      
      if (passosFechados % 100 == 0) {
        Serial.print("[ARDUINO] 🔒 Fechando... ");
        Serial.println(passosFechados);
      }
      
      if (passosFechados > 1500) {
        fechandoForcado = false;
        modoAtual = MODO_MANUAL;
        autoTuneAtivo = false;
        desligarBobinas();
        Serial.println("[ARDUINO] ⚠️ Limite de segurança!");
      }
    }
    return;
  }

  // ==========================================================
  //  MODO MANUAL
  // ==========================================================
  if (modoAtual == MODO_MANUAL) {
    if (manualAbrindo) {
      if (!fc_aberto) {
        if (micros() - ultimoPasso >= TEMPO_ENTRE_PASSOS) {
          ultimoPasso = micros();
          indicePasso--;
          if (indicePasso < 0) indicePasso = 3;
          aplicarPasso(indicePasso);
          posicaoValvula--;
          if (posicaoValvula < 0) posicaoValvula = 0;
          Serial.print("[ARDUINO] 🔓 Abrindo manual: ");
          Serial.println(posicaoValvula);
        }
      } else {
        manualAbrindo = false;
        desligarBobinas();
      }
      return;
    }
    
    if (manualFechando) {
      if (!fc_fechado) {
        if (micros() - ultimoPasso >= TEMPO_ENTRE_PASSOS) {
          ultimoPasso = micros();
          indicePasso++;
          if (indicePasso > 3) indicePasso = 0;
          aplicarPasso(indicePasso);
          posicaoValvula++;
          Serial.print("[ARDUINO] 🔒 Fechando manual: ");
          Serial.println(posicaoValvula);
        }
      } else {
        manualFechando = false;
        desligarBobinas();
      }
      return;
    }
    
    desligarBobinas();
    return;
  }

  // ==========================================================
  //  MODO AUTOMÁTICO - CORRIGIDO
  // ==========================================================
  if (modoAtual == MODO_AUTOMATICO && autoTuneAtivo) {
    
    // ==========================================================
    //  VERIFICA SE O VALOR CALCULADO É VÁLIDO
    // ==========================================================
    if (posicaoCalculada < 0 || posicaoCalculada > PASSOS_ABERTURA_TOTAL) {
      Serial.println("[ARDUINO] ⚠️ VALOR INVÁLIDO! Recalculando...");
      posicaoCalculada = calcularPosicao(alvoGranulometria, tamanhoAtual);
      posicAlvoMotor = posicaoCalculada;
    }
    
    // ==========================================================
    //  GARANTE QUE posicAlvoMotor NUNCA ULTRAPASSE 1100
    // ==========================================================
    if (posicAlvoMotor > PASSOS_ABERTURA_TOTAL) {
      Serial.print("[ARDUINO] ⚠️ posicAlvoMotor > 1100: ");
      Serial.print(posicAlvoMotor);
      Serial.print(" → ");
      posicAlvoMotor = PASSOS_ABERTURA_TOTAL;
      Serial.println(posicAlvoMotor);
    }
    
    if (posicAlvoMotor < 0) {
      posicAlvoMotor = 0;
    }
    
    // ==========================================================
    //  LIMITA PELOS SENSORES FÍSICOS
    // ==========================================================
    if (fc_aberto && posicAlvoMotor > posicaoValvula) {
      posicAlvoMotor = posicaoValvula;
      Serial.println("[ARDUINO] ⛔ LIMITE DE ABERTURA!");
    }
    if (fc_fechado && posicAlvoMotor < posicaoValvula) {
      posicAlvoMotor = posicaoValvula;
      Serial.println("[ARDUINO] ⛔ LIMITE DE FECHAMENTO!");
    }

    // ==========================================================
    //  MOVIMENTA O MOTOR
    // ==========================================================
    if (micros() - ultimoPasso >= TEMPO_ENTRE_PASSOS) {
      ultimoPasso = micros();

      // ABRIR (posicaoValvula < posicAlvoMotor)
      if (posicaoValvula < posicAlvoMotor) {
        if (!fc_aberto) {
          indicePasso--;
          if (indicePasso < 0) indicePasso = 3;
          aplicarPasso(indicePasso);
          posicaoValvula--;
          
          // Mostra progresso a cada 50 passos
          if (posicaoValvula % 50 == 0) {
            Serial.print("[ARDUINO] 🔓 Abrindo: ");
            Serial.println(posicaoValvula);
          }
        }
      }
      // FECHAR (posicaoValvula > posicAlvoMotor)
      else if (posicaoValvula > posicAlvoMotor) {
        if (!fc_fechado) {
          indicePasso++;
          if (indicePasso > 3) indicePasso = 0;
          aplicarPasso(indicePasso);
          posicaoValvula++;
          
          if (posicaoValvula % 50 == 0) {
            Serial.print("[ARDUINO] 🔒 Fechando: ");
            Serial.println(posicaoValvula);
          }
        }
      }
      // POSIÇÃO ATINGIDA
      else {
        desligarBobinas();
        static bool posicaoAtingida = false;
        if (!posicaoAtingida) {
          posicaoAtingida = true;
          Serial.print("[ARDUINO] ✅ Posição atingida: ");
          Serial.println(posicaoValvula);
        }
      }
    }
    return;
  }
}

// ============================================================
//  ENVIO DE STATUS
// ============================================================
void enviarStatus() {
  if (millis() - ultimoStatus >= INTERVALO_STATUS) {
    ultimoStatus = millis();

    bool fc_fechado = (digitalRead(SENSOR_FIM) == LOW);
    bool fc_aberto = (digitalRead(SENSOR_INICIO) == LOW);

    Serial.print("STATUS:");
    Serial.print(tamanhoAtual, 2);
    Serial.print(",");
    Serial.print(fc_fechado ? "1" : "0");
    Serial.print(",");
    Serial.println(fc_aberto ? "1" : "0");
  }
}

// ============================================================
//  DESLIGA AS BOBINAS DO MOTOR
// ============================================================
void desligarBobinas() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}