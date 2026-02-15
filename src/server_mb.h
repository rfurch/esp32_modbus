
#ifndef MY_HEADER_FILE_H // Replace MY_HEADER_FILE_H with a unique identifier for your header
#define MY_HEADER_FILE_H

#endif // MY_HEADER_FILE_H

#include <WiFi.h>


#define MB_COILS_SIZE     64
#define MB_HOLDING_SIZE   110

//-----------------------------------------------------------------------------------------------

#define MAX_MODBUS_CLIENTS 8
#define MODBUS_CLIENT_TIMEOUT 120000 // 120s timeout inactividad

///////////////////////////////////////////////////////////////////////////////
/////// this struct is shared between MODBUS server and middleware (our vars) 
/// we need to keep them sync:  
///    1) changes in MB tables -> middleware vars (init and on change)  
///    2) changes in middleware vars -> MB tables (init and on change)
struct ModbusTables {
    bool coils[MB_COILS_SIZE];
    uint16_t holding[MB_HOLDING_SIZE];
};

static ModbusTables __mb;
//////////////////////////////////////////////////////////////////////////////


enum class ModbusTable {
    COILS,
    HOLDING
};

//-----------------------------------------------------------------------------------------------
//-----------------------------------------------------------------------------------------------

class modbusServer  {

  private:
    WiFiServer      server;
    WiFiClient      clients[MAX_MODBUS_CLIENTS];
    unsigned long   clientLastActivity[MAX_MODBUS_CLIENTS];

  public:
    modbusServer(uint16_t port);
    void begin();
    int clientAlreadyRegistered (WiFiClient newClient);
    int usedSlotsCount();
    int findFreeClientSlot();
    void closeClientSlot(int i);
    uint64_t uptimeMillis();
    bool getCoil(uint16_t addr);
    bool setCoil(uint16_t addr, bool val);
    uint16_t getHoldingRegStatus(uint16_t addr);
    bool setHoldingRegStatus(uint16_t addr, uint16_t val);
    void parseModbusMessage(WiFiClient &client, int slotIndex);
    int process();

    };

    
 // implementacion

  // -------- constructor ----------
  modbusServer::modbusServer(uint16_t port) : server(port) {
      }

  // -------- basic init ----------
  void modbusServer::begin() {
    server.begin();
    Serial.println("MODBUS TCP Server started");
    }

  // ---------- CLIENT UTILS ----------
  int modbusServer::clientAlreadyRegistered (WiFiClient newClient) {
    for (int i = 0; i < MAX_MODBUS_CLIENTS; i++) {
      if ( this->clients[i] == newClient )
        return(1);
      }  
    return(0);
    } 

  // ---------- CLIENT COUNT ----------
  int modbusServer::usedSlotsCount() {
    int n = 0;
    for (int i = 0; i < MAX_MODBUS_CLIENTS; i++) 
      if (this->clients[i] && this->clients[i].connected())
        n++;
    return (n);
    }

  // ---------- FIND CLIENT SLOT ----------
  int modbusServer::findFreeClientSlot() {
    for (int i = 0; i < MAX_MODBUS_CLIENTS; i++) {
      if (!this->clients[i] || !this->clients[i].connected()) { 
        // asegurar que socket viejo esté cerrado
        if (this->clients[i]) this->clients[i].stop();
        return i;
        }
      }
    return -1;
    } 

  // ---------- CLOSE CLIENT  ----------
  void modbusServer::closeClientSlot(int i) {
    if (this->clients[i]) {
      this->clients[i].stop();
      }
    this->clientLastActivity[i] = 0;
    }

  // ---------- uptime millis  ----------
  uint64_t modbusServer::uptimeMillis() {
    return (esp_timer_get_time() / 1000);
    }

  // ---------- get coil status from MB table (not middleware vars)  ----------
  // we reference STATIC GLOBAL variable defined in middleware (vars.h)
  bool modbusServer::getCoil(uint16_t addr) {
    if (addr >= MB_COILS_SIZE) return false;
    return __mb.coils[addr];
    }

  // ---------- set coil status from MB table (not middleware vars)  ----------
  // we reference STATIC GLOBAL variable defined in middleware (vars.h)      
  bool modbusServer::setCoil(uint16_t addr, bool val) {
    int intVal = 0;      
    addr++;   // our addresses start in '1', not '0'

    if (addr >= MB_COILS_SIZE) return false;
    __mb.coils[addr] = val;

    return true;
    }

  // ---------- get holding register status from MB table (not middleware vars)  ----------
  // we reference STATIC GLOBAL variable defined in middleware (vars.h)
  uint16_t modbusServer::getHoldingRegStatus(uint16_t addr) {
    if (addr >= MB_HOLDING_SIZE) return false;
    return __mb.holding[addr];
    }

  // ---------- set holding register status from MB table (not middleware vars)  ----------
  // we reference STATIC GLOBAL variable defined in middleware (vars.h)
  bool modbusServer::setHoldingRegStatus(uint16_t addr, uint16_t val) {
    if (addr >= MB_HOLDING_SIZE) return false;
    __mb.holding[addr] = val;

      return true;
    }


    // ---------- process client request, only a few operations available (most common!)  ----------
    void modbusServer::parseModbusMessage(WiFiClient &client, int slotIndex) {
      uint8_t buffer[260];
      int len = 0;

      // Leer todo lo disponible (hasta 260 bytes)
      unsigned long start = millis();
      while (client.available() && len < (int)sizeof(buffer)) {
        buffer[len++] = client.read();
        // evitar bloqueos eternos
        if (millis() - start > 50) break;
        }

      if (len < 12) return;  // Trama muy corta

      // Actualizar tiempo de actividad al recibir datos
      this->clientLastActivity[slotIndex] = millis();

      // Parsear cabecera Modbus TCP
      //uint16_t transID = (buffer[0] << 8) | buffer[1];
      uint16_t protoID = (buffer[2] << 8) | buffer[3]; 
      uint8_t unitID = buffer[6];
      uint8_t funcCode = buffer[7];
      uint16_t regAddr = (buffer[8] << 8) | buffer[9];
      uint16_t regCount = (buffer[10] << 8) | buffer[11];

      if (protoID != 0) return;  // No es Modbus TCP

      uint8_t response[260];
      int respLen = 0;

      // Función 1: Read Coils
      if (funcCode == 0x01) {
        if ((uint32_t)regAddr + (uint32_t)regCount > MB_COILS_SIZE) {
          // Exception: Illegal Data Address (0x02)
          response[respLen++] = buffer[0];           response[respLen++] = buffer[1];
          response[respLen++] = 0x00;                response[respLen++] = 0x00;
          response[respLen++] = 0x00;                response[respLen++] = 0x03;
          response[respLen++] = unitID;              response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          uint8_t byteCount = (regCount + 7) / 8;

          response[respLen++] = buffer[0];           response[respLen++] = buffer[1];  // Transaction ID lo
          response[respLen++] = 0x00;                response[respLen++] = 0x00;  // Protocol ID lo
          uint16_t dataLen = 3 + byteCount;          response[respLen++] = (dataLen >> 8) & 0xFF;
          response[respLen++] = dataLen & 0xFF;      response[respLen++] = unitID;
          response[respLen++] = funcCode;            response[respLen++] = byteCount;

          // pack coils in bytes
          for (int i = 0; i < byteCount; i++) {
            uint8_t byteVal = 0;
            for (int bit = 0; bit < 8; bit++) {
              uint32_t coilAddr = (uint32_t)regAddr + (i * 8) + bit;
              if (coilAddr < (uint32_t)regAddr + regCount) {
                if (this->getCoil(coilAddr)) {
                  byteVal |= (1 << bit);
                  }
                }
              }
            response[respLen++] = byteVal;
            }
          }
        }

      // Función 5: Write Single Coil
      else if (funcCode == 0x05) {
        if (len < 12) return;
        uint16_t value = (buffer[10] << 8) | buffer[11];

        if (regAddr >= MB_COILS_SIZE) {
          // Error
          response[respLen++] = buffer[0];          response[respLen++] = buffer[1];
          response[respLen++] = 0x00;               response[respLen++] = 0x00;
          response[respLen++] = 0x00;               response[respLen++] = 0x03;
          response[respLen++] = unitID;             response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          if (value == 0xFF00) this->setCoil(regAddr, true);
          else this->setCoil(regAddr, false);

          Serial.print("Write Single Coil: Addr=");       Serial.print(regAddr);
          Serial.print(" Value=");                        Serial.println(value == 0xFF00 ? "ON" : "OFF");

          // Echo de la petición (12 bytes)
          for (int i = 0; i < 12; i++) response[respLen++] = buffer[i];
        }
      }

      // Función 15: Write Multiple Coils
      else if (funcCode == 0x0F && len >= 13) {
        uint8_t byteCount = buffer[12];

        if ((uint32_t)regAddr + (uint32_t)regCount > MB_COILS_SIZE || len < 13 + byteCount) {
          // Error
          response[respLen++] = buffer[0];          response[respLen++] = buffer[1];
          response[respLen++] = 0x00;               response[respLen++] = 0x00;
          response[respLen++] = 0x00;               response[respLen++] = 0x03;
          response[respLen++] = unitID;             response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          for (int i = 0; i < regCount; i++) {
            uint16_t byteIndex = i / 8;
            uint8_t bitIndex = i % 8;
            bool bitValue = (buffer[13 + byteIndex] >> bitIndex) & 0x01;
            this->setCoil(regAddr + i, bitValue);
          }

          Serial.print("Write Multiple Coils: Addr="); Serial.print(regAddr);
          Serial.print(" Count=");                     Serial.println(regCount);

          // Respuesta (12 bytes echo header)
          for (int i = 0; i < 12; i++) response[respLen++] = buffer[i];
        }
      }

      // Función 3: Read Holding Registers
      else if (funcCode == 0x03) {
        if ((uint32_t)regAddr + (uint32_t)regCount > MB_HOLDING_SIZE) {
          // Error: direccion ilegal
          response[respLen++] = buffer[0];           response[respLen++] = buffer[1];
          response[respLen++] = 0x00;                response[respLen++] = 0x00;
          response[respLen++] = 0x00;                response[respLen++] = 0x03;
          response[respLen++] = unitID;              response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          response[respLen++] = buffer[0];           response[respLen++] = buffer[1];
          response[respLen++] = 0x00;                response[respLen++] = 0x00;
          uint16_t dataLen = 3 + (regCount * 2);     response[respLen++] = (dataLen >> 8) & 0xFF;
          response[respLen++] = dataLen & 0xFF;      response[respLen++] = unitID;
          response[respLen++] = funcCode;            response[respLen++] = regCount * 2;

          for (int i = 0; i < regCount; i++) {
//            uint16_t val = __mb.holding[regAddr + i];
            uint16_t val = this->getHoldingRegStatus(regAddr + i);
            response[respLen++] = (val >> 8) & 0xFF;
            response[respLen++] = val & 0xFF;
          }
        }
      }

      // Función 6: Write Single Register
      else if (funcCode == 0x06) {
        if (len < 12) return;
        uint16_t value = (buffer[10] << 8) | buffer[11];

        if (regAddr >= MB_HOLDING_SIZE) {
          // Error
          response[respLen++] = buffer[0];           response[respLen++] = buffer[1];
          response[respLen++] = 0x00;                response[respLen++] = 0x00;
          response[respLen++] = 0x00;                response[respLen++] = 0x03;
          response[respLen++] = unitID;              response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          //__mb.holding[regAddr] = value;
          this->setHoldingRegStatus(regAddr, value);

          Serial.print("Write Single Register: Addr=");        Serial.print(regAddr);
          Serial.print(" Value=");                             Serial.println(value);

          // Echo 12 bytes
          for (int i = 0; i < 12; i++) response[respLen++] = buffer[i];
        }
      }

      // Función 16: Write Multiple Registers
      else if (funcCode == 0x10 && len >= 13) {
        uint8_t byteCount = buffer[12];

        if ((uint32_t)regAddr + (uint32_t)regCount > MB_HOLDING_SIZE || len < 13 + byteCount) {
          // Error
          response[respLen++] = buffer[0];              response[respLen++] = buffer[1];
          response[respLen++] = 0x00;                   response[respLen++] = 0x00;
          response[respLen++] = 0x00;                   response[respLen++] = 0x03;
          response[respLen++] = unitID;                 response[respLen++] = funcCode | 0x80;
          response[respLen++] = 0x02;
        } else {
          for (int i = 0; i < regCount; i++) {
            uint16_t val = (buffer[13 + i * 2] << 8) | buffer[13 + i * 2 + 1];
            //__mb.holding[regAddr + i] = val;
            this->setHoldingRegStatus(regAddr + i, val);
          }

          Serial.print("Write Multiple Registers: Addr=");      Serial.print(regAddr);
          Serial.print(" Count=");                              Serial.println(regCount);

          // Respuesta (12 bytes echo) 
          for (int i = 0; i < 12; i++) response[respLen++] = buffer[i];
        }
      }

      // Si hay respuesta, enviarla
      if (respLen > 0) {
        client.write(response, respLen);
        // no forzamos client.flush() para evitar bloqueos; W5500 manda en background
        clientLastActivity[slotIndex] = millis();
      }
    }

    // ---------- server process. call periodically!  ----------
    int modbusServer::process() {

      WiFiClient newClient = this->server.available();

      if (newClient) {
        if (  this->clientAlreadyRegistered (newClient) )
          {
          //Serial.println("client already present! ");
          } 
        else {
        
          int slot = this->findFreeClientSlot();
          if (slot >= 0) {
            this->clients[slot] = newClient;
            this->clientLastActivity[slot] = millis();
            Serial.print("Cliente nuevo en slot ");
            Serial.println(slot);
            } 
          else {
            // No hay slot libre: rechazamos (recordar: W5500 tiene 8 sockets)
            Serial.println("No hay slot libre — rechazando cliente");
            newClient.stop();
            }
          }  
        }

      // Procesar clientes activos
      for (int i = 0; i < MAX_MODBUS_CLIENTS; i++) {
        if (!this->clients[i]) continue;

        if (!this->clients[i].connected()) {
          // cerramos si ya desconectado
          this->closeClientSlot(i);
          continue;
          }

        // Si hay datos disponibles procesarlos
        if (this->clients[i].available()) {
          this->parseModbusMessage(this->clients[i], i);
          }

        // Timeout por inactividad
        if (this->clientLastActivity[i] && (millis() - this->clientLastActivity[i] > MODBUS_CLIENT_TIMEOUT)) {
          Serial.print("Cliente timeout en slot ");
          Serial.println(i);
          closeClientSlot(i);
          }
        }
      return(0);  
      }




//-----------------------------------------------------------------------------------------------
//-----------------------------------------------------------------------------------------------
//-----------------------------------------------------------------------------------------------

