#include <Arduino.h>
#include <WiFi.h>

#define VAR_DEBUG 1   // set to 0 to disable

#include "server_mb.h"

// (includes y defines iguales al anterior)
bool                  __wifiStarted = false;

modbusServer  mbserver(502);  // modbus TCP server

// ================================================ 
// ================================================ 

void     wifiStart() {
  IPAddress    ip;     IPAddress    mask; IPAddress    gw;
  String       ssid;   String       pass;
  static int   retry = 0;

  if ( WiFi.status() != WL_CONNECTED ) {
    if ( retry == 0 ) {  // first time of after a minute of WiFi connection attempts

      ip = IPAddress(192, 168, 2, 2);
      gw = IPAddress(192, 168, 2, 1);
      mask = IPAddress(255, 255, 255, 0);
      ssid = "curry3";
      pass = "tato1828";
      
      Serial.print("startWiFi -> ssid: "); Serial.print(ssid);
      Serial.print(" pass: "); Serial.println(pass);
      Serial.print(" IP / GW / MASK: "); Serial.print(ip); 
      Serial.print(" / "); Serial.print(gw);
      Serial.print(" / "); Serial.println(mask);
      
      WiFi.mode(WIFI_STA);
      WiFi.disconnect(true);
      delay(200);
      WiFi.config( ip, gw, mask );
      delay(200);
      WiFi.begin( ssid.c_str(), pass.c_str());

      Serial.print("Conectando WiFi");
      delay(200);

      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi conectado: " + WiFi.localIP().toString());

        //// !!!!!!!!!!!!!!!!!!!!!!!!!!!!! 
        mbserver.begin();  // start UDP and TCP Servers
        }
      }
    if ( ++retry > 120 ) {    // after a minute do a complete  WiFi restart
      retry = 0;
      } 
    else {
      delay(500);
      Serial.print(".");
      }         
    }
  }

// ============== Setup ============
void setup() {
  Serial.begin(115200);
  Serial.println("Starting...");
  __wifiStarted = false;

  delay(500);
}

// ============== Loop ============
void loop() {

  static int n = 0; 
  int value = 0;
  static int prevWifiStatus = 0;
  static int counter1=0;

  if ( WiFi.status() == WL_CONNECTED) {
    __wifiStarted = true;

    if ( prevWifiStatus !=  __wifiStarted )
      Serial.println(" Wifi Connected! ");

    prevWifiStatus =  __wifiStarted;  
    mbserver.process();
    }
  else {
    __wifiStarted = false;
    if ( prevWifiStatus !=  __wifiStarted )
      Serial.println(" Wifi Disconnected!!!  retrying !!!! ");
    prevWifiStatus =  __wifiStarted;  
    wifiStart();
    }

  delay(5);
}

// ================================================ 
// ================================================ 
