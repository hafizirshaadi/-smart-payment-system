#include <SPI.h>
#include <MFRC522.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define RST_PIN 9        // Reset pin for RFID module
#define SS_PIN 10        // Slave select pin for RFID module
#define BUTTON_PIN 2     // Pin D2 for the push button

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);


MFRC522 mfrc522(SS_PIN, RST_PIN);  // Create an MFRC522 instance

// Flag to keep track of current mode
bool scanMode = true;  // true = continuous scan, false = scan on "SCAN" command
bool paymentTriggered = false;    // Indicates if ESP32 has triggered a PAYMENT

bool messageOnScreen = false;
unsigned long lastDisplayUpdate = 0;

void setup() {

if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
  Serial.println(F("OLED init failed"));
  for (;;);  // Don't continue if OLED is not found
}
display.clearDisplay();
display.setTextSize(1);
display.setTextColor(SSD1306_WHITE);
display.setCursor(0, 0);
display.println("System Starting...");
display.display();
delay(1500);


  Serial.begin(9600);       // Start serial communication to send data to ESP32
  SPI.begin();              // Start SPI bus
  mfrc522.PCD_Init();       // Initialize the RFID reader
  
  pinMode(BUTTON_PIN, INPUT_PULLUP);  // Set button pin as input with internal pull-up resistor

  Serial.println("Ready to scan. Waiting for button press to toggle mode...");
}

void loop() {
  // Check for button press to toggle mode
  static bool lastButtonState = HIGH;  // Initially, the button is not pressed
  bool buttonState = digitalRead(BUTTON_PIN);

  // If the button is pressed (and was not pressed before), toggle the mode
  if (lastButtonState == HIGH && buttonState == LOW) {
    scanMode = !scanMode;  // Toggle scan mode

 display.clearDisplay();
    display.setTextSize(2);
    display.setTextColor(SSD1306_WHITE);

    String msg = scanMode ? "Buying" : "Register";
    int16_t x, y;
    uint16_t w, h;
    display.getTextBounds(msg, 0, 0, &x, &y, &w, &h);
    display.setCursor((SCREEN_WIDTH - w) / 2, (SCREEN_HEIGHT - h) / 2);
    display.println(msg);
    display.display();

    Serial.println(scanMode ? "Mode 1: Buying System" : "Mode 2: Waiting for 'SCAN' command from ESP32.");

    lastDisplayUpdate = millis();
    messageOnScreen = true;

    delay(300);  // debounce delay
  }
  lastButtonState = buttonState;

  // Clear display after 4 seconds of no new press
  if (messageOnScreen && (millis() - lastDisplayUpdate > 4000)) {
    display.clearDisplay();
    display.display();
    messageOnScreen = false;
  }
 
  lastButtonState = buttonState;

  // Mode 1: Continuously scan for RFID cards
 if (scanMode) {
    // Listen for "PAYMENT" command
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();

      if (command == "PAYMENT") {
        //Serial.println("PAYMENT command received. Ready to scan RFID...");
        paymentTriggered = true;
      }
    }

    // Scan only if triggered
    if (paymentTriggered && mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      String uid = "";
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        uid += String(mfrc522.uid.uidByte[i], HEX);
      }

      Serial.println(uid);  // Send UID back to ESP32

      // Halt and stop scanning
      mfrc522.PICC_HaltA();
      mfrc522.PCD_StopCrypto1();
      paymentTriggered = false;  // Disable until another "PAYMENT" comes
      //Serial.println("RFID scanned. Waiting for next PAYMENT trigger...");
    }
  }
  // Mode 2: Wait for the "SCAN" command from ESP32
  else {
    if (Serial.available()) {
      String command = Serial.readString();
      command.trim();  // Trim any excess whitespace/newlines

      if (command == "SCAN") {
        // Print to Serial Monitor that the scan has started
        //Serial.println("Scanning for RFID card...");
        
        if (mfrc522.PICC_IsNewCardPresent()) {
          if (mfrc522.PICC_ReadCardSerial()) {
            String uid = "";  // String to store the UID of the card
            
            // Get the UID of the card and convert it to a hex string
            for (byte i = 0; i < mfrc522.uid.size; i++) {
              uid += String(mfrc522.uid.uidByte[i], HEX);  // Convert each byte of the UID to hex
            }

            // Print the UID to the Serial Monitor
            Serial.println(uid);

            // Halt the card to complete the read
            mfrc522.PICC_HaltA();
            mfrc522.PCD_StopCrypto1();
          }
        } else {
          Serial.println("No RFID card detected.");
        }
      }
    }
  }
}
