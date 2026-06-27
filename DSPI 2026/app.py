# ============================================================
#  SISTEMA DE BLENDING - APP.PY CORRIGIDO
#  COM AUTO-DETECÇÃO DE PORTA
# ============================================================

from flask import Flask, render_template, request, jsonify
import serial
import serial.tools.list_ports
import time
from threading import Thread

app = Flask(__name__)

# --- CONFIGURAÇÃO ---
BAUD_RATE = 9600
PORTA_SERIAL = None  # Será detectada automaticamente

# --- VARIÁVEIS GLOBAIS ---
arduino = None
dados_sistema = {
    "tamanho": 1.0,
    "fc1": 0,
    "fc2": 0,
    "conectado": False,
    "posicao": 0,
    "modo": "MANUAL"
}
thread_ativa = True

# ============================================================
#  DETECÇÃO AUTOMÁTICA DA PORTA
# ============================================================

def encontrar_arduino():
    """Tenta encontrar o Arduino automaticamente"""
    global PORTA_SERIAL
    
    print("\n🔍 Procurando Arduino...")
    
    # Lista todas as portas
    portas = serial.tools.list_ports.comports()
    
    if not portas:
        print("   ❌ Nenhuma porta encontrada!")
        print("   Verifique o cabo USB e os drivers")
        return None
    
    # 1. Procura por portas com nomes de Arduino
    for porta in portas:
        desc = porta.description.upper()
        print(f"   📌 {porta.device} - {porta.description}")
        
        if any(key in desc for key in ['ARDUINO', 'USB SERIAL', 'CH340', 'CP210', 'COM']):
            print(f"   ✅ Arduino encontrado: {porta.device}")
            PORTA_SERIAL = porta.device
            return PORTA_SERIAL
    
    # 2. Se não encontrou, tenta portas comuns
    portas_comuns = ['COM3', 'COM4', 'COM5', 'COM6', 'COM7', 'COM8', '/dev/ttyUSB0', '/dev/ttyACM0']
    for porta in portas_comuns:
        try:
            test = serial.Serial(porta, BAUD_RATE, timeout=0.5)
            test.close()
            print(f"   ✅ Porta encontrada: {porta}")
            PORTA_SERIAL = porta
            return PORTA_SERIAL
        except:
            continue
    
    print("   ❌ Nenhum Arduino encontrado!")
    return None

# ============================================================
#  CONEXÃO SERIAL
# ============================================================

def conectar_arduino():
    global arduino, dados_sistema, PORTA_SERIAL
    
    try:
        # Fecha conexão existente
        if arduino and arduino.is_open:
            arduino.close()
            time.sleep(1)
        
        # Encontra a porta se não estiver definida
        if PORTA_SERIAL is None:
            if encontrar_arduino() is None:
                dados_sistema["conectado"] = False
                return False
        
        print(f"🔌 Conectando a {PORTA_SERIAL}...")
        arduino = serial.Serial(PORTA_SERIAL, BAUD_RATE, timeout=1)
        time.sleep(3)  # Aguarda o reset do Arduino
        
        # Limpa buffers
        arduino.reset_input_buffer()
        arduino.reset_output_buffer()
        
        # TESTE DE COMUNICAÇÃO
        print("   📤 Testando comunicação...")
        arduino.write(b"STATUS\n")
        arduino.flush()
        time.sleep(0.5)
        
        # Verifica se o Arduino respondeu
        if arduino.in_waiting > 0:
            resposta = arduino.readline().decode('utf-8', errors='ignore').strip()
            if resposta:
                print(f"   ✅ Arduino respondeu: {resposta[:50]}")
        else:
            print("   ⚠️ Arduino não respondeu ao teste, mas continuando...")
        
        dados_sistema["conectado"] = True
        print(f"✅ Conectado ao Arduino na porta {PORTA_SERIAL}")
        return True
        
    except serial.SerialException as e:
        print(f"❌ Erro de serial: {e}")
        print("   Verifique se a porta está correta e se o Arduino está conectado")
        dados_sistema["conectado"] = False
        arduino = None
        return False
    except Exception as e:
        print(f"❌ Erro ao conectar: {e}")
        dados_sistema["conectado"] = False
        arduino = None
        return False

def enviar_comando(comando):
    """Envia comando para o Arduino"""
    global arduino
    
    if arduino is None or not arduino.is_open:
        print("   ❌ Arduino não conectado")
        return False
    
    try:
        arduino.reset_input_buffer()
        arduino.reset_output_buffer()
        time.sleep(0.05)
        
        bytes_enviados = arduino.write(comando.encode('utf-8'))
        arduino.flush()
        
        print(f"   ✅ Enviado: {comando.strip()}")
        
        time.sleep(0.2)
        
        if arduino.in_waiting > 0:
            resposta = arduino.readline().decode('utf-8', errors='ignore').strip()
            if resposta:
                print(f"   📨 {resposta}")
        
        return bytes_enviados > 0
        
    except Exception as e:
        print(f"   ❌ Erro ao enviar: {e}")
        return False

# ============================================================
#  THREAD DE LEITURA
# ============================================================

def ler_dados_arduino():
    global dados_sistema, thread_ativa, arduino
    
    print("📡 Thread de leitura iniciada")
    
    while thread_ativa:
        try:
            if arduino and arduino.is_open:
                if arduino.in_waiting > 0:
                    linha = arduino.readline().decode('utf-8', errors='ignore').strip()
                    
                    if linha.startswith("STATUS:"):
                        try:
                            partes = linha.replace("STATUS:", "").split(",")
                            if len(partes) >= 3:
                                dados_sistema["tamanho"] = float(partes[0])
                                dados_sistema["fc1"] = int(partes[1])
                                dados_sistema["fc2"] = int(partes[2])
                        except:
                            pass
                    elif linha:
                        print(f"   📨 {linha}")
            else:
                time.sleep(2)
        except Exception as e:
            print(f"   ❌ Erro na leitura: {e}")
            time.sleep(1)
        
        time.sleep(0.05)

# ============================================================
#  ROTAS DO SERVIDOR
# ============================================================

@app.route('/')
def home():
    return render_template('index.html')

@app.route('/api/status', methods=['GET'])
def obter_status():
    return jsonify(dados_sistema)

@app.route('/api/comando', methods=['POST'])
def processar_comando():
    try:
        dados = request.get_json()
        print(f"\n📨 Comando do site: {dados}")
        
        if not dados:
            return jsonify({"status": "erro", "mensagem": "Dados inválidos"}), 400
        
        acao = dados.get('acao', '').strip()
        alvo = dados.get('alvo', '5.0')
        
        # Verifica conexão
        if arduino is None or not arduino.is_open:
            print("   🔄 Tentando reconectar...")
            if not conectar_arduino():
                return jsonify({
                    "status": "erro",
                    "mensagem": "Arduino não conectado! Verifique o cabo USB."
                }), 500
        
        # --- COMANDOS MANUAIS ---
        if acao.startswith('MANUAL_'):
            if enviar_comando(f"{acao}\n"):
                return jsonify({"status": "sucesso", "mensagem": f"✅ {acao}"})
            return jsonify({"status": "erro", "mensagem": "❌ Falha"}), 500
        
        # --- CORTAR FLUXO ---
        if acao.upper() in ['DESLIGAR', 'CORTAR', 'CORTAR_FLUXO', 'PARAR', 'STOP']:
            print("   🔴 CORTANDO FLUXO...")
            
            for tentativa in range(3):
                if enviar_comando("DESLIGAR\n"):
                    return jsonify({
                        "status": "sucesso",
                        "mensagem": "✅ Fluxo cortado! Válvula fechando..."
                    })
                time.sleep(0.2)
            
            return jsonify({"status": "erro", "mensagem": "❌ Falha ao cortar fluxo"}), 500
        
        # --- AUTO TUNE ---
        if acao.upper() in ['LIGAR', 'START', 'AUTO TUNE', 'AUTOTUNE', 'AUTO']:
            print("   🟢 INICIANDO AUTO TUNE...")
            
            try:
                alvo_float = float(alvo.replace(',', '.'))
                alvo_float = max(1.0, min(10.0, alvo_float))
                alvo = f"{alvo_float:.1f}"
            except:
                alvo = "5.0"
            
            if enviar_comando(f"AUTO_TUNE:{alvo}\n"):
                return jsonify({
                    "status": "sucesso",
                    "mensagem": f"✅ Auto Tune iniciado! Alvo: {alvo} mm"
                })
            return jsonify({"status": "erro", "mensagem": "❌ Falha"}), 500
        
        return jsonify({"status": "erro", "mensagem": f"Comando '{acao}' desconhecido"}), 400
            
    except Exception as e:
        print(f"   ❌ Erro: {e}")
        return jsonify({"status": "erro", "mensagem": str(e)}), 500

# ============================================================
#  INICIALIZAÇÃO
# ============================================================

if __name__ == '__main__':
    print("=" * 60)
    print("🚀 SISTEMA DE BLENDING DE MINÉRIO")
    print("=" * 60)
    print("📐 FÓRMULA: P = 550 × (10 - G_alvo) / (G_alvo - G_sensor)")
    print("=" * 60)
    
    # Tenta conectar ao Arduino
    conectar_arduino()
    
    if arduino is None or not arduino.is_open:
        print("\n⚠️  ARDUINO NÃO CONECTADO!")
        print("   O sistema vai funcionar em modo de teste (sem Arduino)")
        print("   Verifique:")
        print("   1. Cabo USB conectado")
        print("   2. Monitor Serial do Arduino IDE FECHADO")
        print("   3. Driver do Arduino instalado")
        print("   4. Porta COM correta")
    
    # Inicia thread de leitura
    thread = Thread(target=ler_dados_arduino, daemon=True)
    thread.start()
    
    print("\n🌐 Servidor: http://localhost:5000")
    print("=" * 60)
    print("💡 COMO USAR:")
    print("   🔓 ABRIR → Segure para abrir, solte para parar")
    print("   🔒 FECHAR → Segure para fechar, solte para parar")
    print("   🤖 Auto Tune → Modo automático com blending")
    print("   ⏹️ Cortar Fluxo → Fecha completamente")
    print("=" * 60)
    
    try:
        app.run(host='0.0.0.0', port=5000, debug=False, use_reloader=False)
    except KeyboardInterrupt:
        print("\n🛑 Desligando sistema...")
        thread_ativa = False
        if arduino and arduino.is_open:
            arduino.close()
        print("✅ Sistema desligado")