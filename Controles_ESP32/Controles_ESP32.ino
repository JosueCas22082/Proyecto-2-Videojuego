#include <Bluepad32.h>

// ==== Configuracion UART hacia STM32 Nucleo ====
#define UART_TX_PIN 17
#define UART_RX_PIN 16
#define UART_BAUD   115200

// Periodo fijo de envio (ms)
static const unsigned long SEND_PERIOD_MS = 100;

ControllerPtr pads[BP32_MAX_GAMEPADS];  // hasta 4 mandos
char lastCmd[2] = {'S', 'S'};           // comando actual de cada mando
bool bothConnected = false;              // bandera: ambos conectados

unsigned long lastSend = 0;

// ------------------------------------------------
// Devuelve comando segun botones: Triangulo, X, Circulo, Cuadrado
// ------------------------------------------------
char getButtonCmd(ControllerPtr ctl) {
  if (!ctl || !ctl->isConnected() || !ctl->isGamepad()) return 'S';

  // mapeo: Triangulo (U), X (D), Circulo (R), Cuadrado (L)
  if (ctl->y()) return 'U';  // Triangulo
  if (ctl->a()) return 'D';  // X
  if (ctl->b()) return 'R';  // Circulo
  if (ctl->x()) return 'L';  // Cuadrado

  return 'S'; // sin boton presionado
}

// ------------------------------------------------
// Envia siempre "C1,C2\n" cada 100 ms cuando ambos estan conectados
// ------------------------------------------------
void sendUART() {
  unsigned long now = millis();
  if (now - lastSend < SEND_PERIOD_MS) return;
  lastSend = now;

  // Formato: solo letras "U,D\n" (sin indices 1/2)
  Serial2.printf("%c,%c\n", lastCmd[0], lastCmd[1]);
  // Log opcional por USB
  Serial.printf("[UART] -> %c,%c\n", lastCmd[0], lastCmd[1]);
}

// ------------------------------------------------
// Callbacks de conexion y desconexion
// ------------------------------------------------
void onConnectedController(ControllerPtr ctl) {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    if (!pads[i]) {
      pads[i] = ctl;
      Serial.printf("[BP32] Controller %d connected\n", i + 1);
      break;
    }
  }

  bothConnected = (pads[0] && pads[1] &&
                   pads[0]->isConnected() && pads[1]->isConnected());

  if (bothConnected) {
    Serial.println("✅ Both controllers connected! Starting game control...");
    // En cuanto ambos estan conectados, inicializa a 'S'
    lastCmd[0] = 'S';
    lastCmd[1] = 'S';
    lastSend = 0;  // dispara envio inmediato
  }
}

void onDisconnectedController(ControllerPtr ctl) {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    if (pads[i] == ctl) {
      pads[i] = nullptr;
      Serial.printf("[BP32] Controller %d disconnected\n", i + 1);
      break;
    }
  }
  bothConnected = false;
  Serial.println("❌ Waiting for both controllers to reconnect...");
  // Opcional: puedes mandar S,S aqui una vez si quieres
}

// ------------------------------------------------
// Procesa el estado de ambos controles
// ------------------------------------------------
void processControllers() {
  if (!bothConnected) return;

  ControllerPtr c1 = pads[0];
  ControllerPtr c2 = pads[1];

  // Lee siempre y manda cada 100 ms (aunque sea 'S')
  lastCmd[0] = getButtonCmd(c1);  // U/D/L/R/S
  lastCmd[1] = getButtonCmd(c2);

  sendUART();
}

// ------------------------------------------------
// Setup
// ------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial2.begin(UART_BAUD, SERIAL_8N1, UART_RX_PIN, UART_TX_PIN);

  Serial.println("\n=== Bluepad32 - PS5 Buttons to UART (100ms heartbeat) ===");
  BP32.setup(&onConnectedController, &onDisconnectedController);
  BP32.enableVirtualDevice(false);
  BP32.enableNewBluetoothConnections(true);

  Serial.println("[BP32] Pair both PS5 controllers with PS + Create (Share)");
  Serial.println("[BP32] Waiting for both controllers...");
}

// ------------------------------------------------
// Loop
// ------------------------------------------------
void loop() {
  if (BP32.update())
    processControllers();

  // Telemetria mientras no esten ambos conectados
  if (!bothConnected) {
    static uint32_t t = 0;
    if (millis() - t > 1000) {
      t = millis();
      Serial.printf("[BP32] slot0=%s | slot1=%s\n",
        (pads[0] && pads[0]->isConnected()) ? "ON" : "--",
        (pads[1] && pads[1]->isConnected()) ? "ON" : "--");
    }
  }

  delay(10);
}