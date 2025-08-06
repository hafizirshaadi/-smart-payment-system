#include <WiFi.h>
#include <time.h>
#include <ESPAsyncWebServer.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define SD_CS_PIN 5  // Chip Select pin for SD card
#define BUTTON_PIN 4  // New button pin for triggering total and payment process

#define GREEN_LED 26
#define RED_LED 27

// Create the lcd object with I2C address 0x27 (or 0x3F if 0x27 doesn't work)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Wi-Fi credentials
const char *ssid = "Halim_wifi@unifi";
const char *password = "lot9697p";


//const char* ssid = "Suasana A-16-13_2.4G";
//const char* password = "rentdeer@A1613";

//const char* ssid = "HAFIZ IRSHAADI ’s iPhone";
//const char* password = "Octopus1110";

// Create an instance of the web server
AsyncWebServer server(80);

// Store the IP address for displaying
String ipAddress;

// Define a struct to represent a food item in the cart
struct CartItem {
  String food_name;
  int quantity;
  float price;  // Price of each item
};

float lastPurchaseTotal = 0.0;  // Store total amount for the last transaction

// Use a vector to store the cart items
std::vector<CartItem> cartItems;  

// Variable to store the scanned RFID ID
String scannedRFID = "";

// Initialize serial communication with the Arduino Nano (RX and TX pins)
HardwareSerial mySerial(1);  

// Tracking for button state
bool totalCalculated = false;

String generateCartHTML() {
  String html = R"rawliteral(
  <style>
    .cart-container {
      background-color: #1A1A2E;
      border-radius: 12px;
      padding: 20px;
      box-shadow: 0 8px 16px rgba(0,0,0,0.4);
      color: #F9F9F9;
    }
    .cart-item {
      padding: 10px;
      margin-bottom: 8px;
      background-color: #16213E;
      border-radius: 8px;
    }
    .cart-item span {
      display: inline-block;
      min-width: 180px;
    }
    .cart-item button {
      background-color: #E94560;
      color: #fff;
      border: none;
      padding: 5px 10px;
      border-radius: 6px;
      cursor: pointer;
      transition: 0.2s ease;
    }
    .cart-item button:hover {
      background-color: #c43f54;
    }
    .total {
      margin-top: 15px;
      font-size: 18px;
      color: #AFDDE5;
    }
    .back-link {
      display: block;
      margin-top: 20px;
      color: #AFDDE5;
      text-decoration: underline;
    }
    .back-button {
  text-decoration: none;
  color: #fff;
  background: linear-gradient(135deg, #964734, #0FA4AF);
  padding: 10px 20px;
  border-radius: 8px;
  display: inline-block;
  margin-top: 20px;
  box-shadow: 0 4px 8px rgba(0, 0, 0, 0.2);
  transition: background 0.3s, transform 0.2s;
  font-weight: bold;
}

.back-button:hover {
  background: linear-gradient(135deg, #0FA4AF, #964734);
  transform: scale(1.05);
}

.back-button {
  display: inline-block;
  margin-top: 20px;
  padding: 10px 20px;
  background: linear-gradient(135deg, #964734, #0FA4AF);
  color: #fff;
  text-decoration: none;
  border-radius: 8px;
  box-shadow: 0 4px 8px rgba(0, 0, 0, 0.2);
  font-weight: bold;
  transition: background 0.3s, transform 0.2s;
}
.back-button:hover {
  background: linear-gradient(135deg, #0FA4AF, #964734);
  transform: scale(1.05);
}
.cart-actions {
  display: flex;
  justify-content: space-between;
  align-items: center;
  flex-wrap: wrap;
  gap: 10px;
  margin-top: 20px;
}

.checkout-button {
  background-color: #0FA4AF;
  color: white;
  padding: 12px 24px;
  border: none;
  border-radius: 8px;
  font-weight: bold;
  text-decoration: none;
  transition: background-color 0.3s;
}

.checkout-button:hover {
  background-color: #0d8c98;
}

.clear-button {
  background-color: #964734;
  color: white;
  padding: 10px 18px;
  border: none;
  border-radius: 8px;
  font-weight: bold;
  font-size: 14px;
  transition: background-color 0.3s, transform 0.2s;
}

.clear-button:hover {
  background-color: #7e3b2b;
  transform: scale(1.03);
}




  </style>
  <div class='cart-container'>
    <h2>🛒 Cart</h2>
  )rawliteral";

  float total = 0;
  for (size_t i = 0; i < cartItems.size(); i++) {
    float itemTotal = cartItems[i].quantity * cartItems[i].price;
    total += itemTotal;

    html += "<div class='cart-item'>";
    html += "<span>" + cartItems[i].food_name + " x" + String(cartItems[i].quantity) + "</span>";
    html += " RM" + String(itemTotal, 2);
    html += " <button onclick=\"adjustQuantity('" + cartItems[i].food_name + "', 'minus')\">&minus;</button>";
    html += "</div>";
  }

  html += "<div class='total'>Total: RM" + String(total, 2) + "</div>";

html += "<div class='cart-actions'>";
if (cartItems.size() > 0) {
  html += "<div class='cart-actions'>";
  html += "<a href='/payment' class='checkout-button'>Proceed to Payment</a>";
  html += "<button onclick='clearCart()' class='clear-button'>🗑️ Clear Cart</button>";
  html += "</div>";

}
html += "<a href='/' class='back-button'>⬅️ Back to Main Page</a>";
html += "</div>";


  lastPurchaseTotal = total;
  return html;
}


void logTransaction(String studentID, String foodName, float price, String timestamp) {
  String filename = "/transactions_" + studentID + ".csv";
  File file = SD.open(filename, FILE_APPEND);
  if (file) {
    file.println(foodName + "," + String(price, 2) + "," + timestamp);
    file.close();
    Serial.println("Transaction logged.");
  } else {
    Serial.println("Failed to open transaction file.");
  }
}

void blink(uint8_t pin, uint16_t ms = 2000) {   
  digitalWrite(pin, HIGH);
  delay(ms);
  digitalWrite(pin, LOW);
}

void setup() {

pinMode(GREEN_LED, OUTPUT);
pinMode(RED_LED,   OUTPUT);
digitalWrite(GREEN_LED, LOW);   // make sure both are off at boot
digitalWrite(RED_LED,   LOW);

lcd.init();
lcd.backlight();
lcd.clear();
lcd.setCursor(0, 0);
lcd.print("Starting system...");
delay(1000);

  Serial.begin(115200);  // Start Serial Monitor for ESP32 debugging
  mySerial.begin(9600, SERIAL_8N1, 16, 17);  // RX=16, TX=17 (Serial communication with Nano)

  pinMode(BUTTON_PIN, INPUT_PULLUP);  

  // WiFi connection
  WiFi.begin(ssid, password);  

  // Wait for WiFi to connect
lcd.clear();
lcd.setCursor(0, 0);
lcd.print("Connecting WiFi");
while (WiFi.status() != WL_CONNECTED) {
  delay(1000);
  Serial.println("Connecting to WiFi...");
  lcd.setCursor(0, 1);
  lcd.print(".");
}
lcd.clear();
lcd.setCursor(0, 0);
lcd.print("WiFi Connected");
Serial.println("Connected to WiFi");
delay(1000);


    initNTP();  // Initialize NTP sync
  time_t now = time(nullptr);  // Optional: print current time
  Serial.println(ctime(&now));

lcd.clear();
lcd.setCursor(0, 0);
lcd.print("Time Synced");
lcd.setCursor(0, 1);
lcd.print(&ctime(&now)[11]); // Show time part only (HH:MM:SS)
delay(3000);

  // Store the IP address for the main page
  ipAddress = WiFi.localIP().toString();
  Serial.print("ESP32 IP Address: ");
  Serial.println(ipAddress);

lcd.clear();
lcd.setCursor(0, 0);
lcd.print("IP Address:");
lcd.setCursor(0, 1);
lcd.print(ipAddress);
delay(2000);  // Show it for 2 seconds

  // Initialize the SPI bus for SD card
  SPI.begin(18, 19, 23, SD_CS_PIN);

lcd.clear();
lcd.setCursor(0, 0);
lcd.print("Init SD Card...");

// Initialize SD card
if (!SD.begin(SD_CS_PIN)) {
  Serial.println("SD Card initialization failed!");
  lcd.setCursor(0, 1);
  lcd.print("SD Init Failed");
  return;
}

Serial.println("SD Card initialized successfully!");
lcd.setCursor(0, 1);
lcd.print("SD Ready!");
delay(1000);

// Now show project name
lcd.clear();
lcd.setCursor(0, 0);
lcd.print("  School Smart");
lcd.setCursor(0, 1);
lcd.print(" Buying System");
delay(1500);  // Optional delay to display project name before moving on

  // Serve the HTML main page with the IP address and hyperlinks
server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Smart Buying System</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }

      .container {
        background-color: #024950;
        padding: 40px 30px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.5);
        text-align: center;
        width: 90%;
        max-width: 500px;
      }

      h1 {
        color: white;
        margin-bottom: 25px;
        padding: 10px 0;
        border-radius: 10px;
        background: linear-gradient(to right, #0FA4AF, #024950);
        box-shadow: 0 4px 8px rgba(0,0,0,0.3);
      }

      .ip {
        margin-bottom: 25px;
        font-style: italic;
        color: #AFDDE5;
      }

      a {
        text-decoration: none;
        color: #ffffff;
        background-color: #964734;
        padding: 10px 25px;
        margin: 8px 0;
        border-radius: 8px;
        display: inline-block;
        transition: background-color 0.3s, transform 0.2s;
        box-shadow: 0 4px 6px rgba(0,0,0,0.3);
      }

      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>Smart Buying System</h1>
      <div class='ip'>ESP32 IP Address: )rawliteral" + ipAddress + R"rawliteral(</div>
      <a href='/register'>Register Student</a><br>
      <a href='/list'>View Registered Students</a><br>
      <a href='/food-register'>Register Food</a><br>
      <a href='/food-images'>View Food Images</a><br>
      <a href='/buy'>Buy Food</a><br>
      <a href='/transactions'>Transaction History</a><br>
      <a href='/food-list'>View & Delete Food</a><br>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});


  // Serve the registration form
server.on("/register", HTTP_GET, [](AsyncWebServerRequest *request){
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Register Student</title>
    <style>
      body {
        margin: 0;
        padding: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background-color: #024950;
        padding: 40px 30px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        width: 90%;
        max-width: 500px;
      }
      h1 {
        text-align: center;
        color: white;
        margin-bottom: 30px;
        background: linear-gradient(to right, #0FA4AF, #024950);
        padding: 10px;
        border-radius: 10px;
        box-shadow: 0 4px 8px rgba(0,0,0,0.3);
      }
      form {
        display: flex;
        flex-direction: column;
      }
      input, button {
        padding: 10px;
        margin: 8px 0;
        border: none;
        border-radius: 6px;
        font-size: 16px;
      }
      input[type='text'],
      input[type='number'],
      input[type='password'] {
        background-color: #AFDDE5;
        color: #003135;
      }
      input[type='submit'],
      button {
        background-color: #964734;
        color: white;
        cursor: pointer;
        transition: background-color 0.3s, transform 0.2s;
      }
      input[type='submit']:hover,
      button:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
      .back-button {
  display: inline-block;
  margin-top: 20px;
  padding: 10px 20px;
  background: linear-gradient(135deg, #964734, #0FA4AF);
  color: #fff;
  text-decoration: none;
  border-radius: 8px;
  box-shadow: 0 4px 8px rgba(0, 0, 0, 0.2);
  font-weight: bold;
  transition: background 0.3s, transform 0.2s;
}
.back-button:hover {
  background: linear-gradient(135deg, #0FA4AF, #964734);
  transform: scale(1.05);
}
    </style>
  </head>
  <body>
    <div class="container">
      <h1>Student Registration</h1>
      <form action="/register" method="POST">
        Student ID: <input type="text" id="student_id" name="student_id" value=")rawliteral" + scannedRFID + R"rawliteral(" readonly>
        <button type="button" onclick="scanRFID()">Scan Student Card</button>
        Name: <input type="text" name="name" required>
        Class: <input type="text" name="class" required>
        Emergency Contact: <input type="text" name="emergency_contact" required>
        Nickname: <input type="text" name="nickname" required>
        Balance: <input type="number" name="balance" value="0" required>
        Pin Number: <input type="password" name="pin" required>
        <input type="submit" value="Register">
      </form>
      <a href="/" class="back-button">⬅️ Back to Main Page</a>
    </div>
    <script>
      function scanRFID() {
        fetch('/scan').then(response => response.text()).then(data => {
          document.getElementById('student_id').value = data;
        });
      }
    </script>
  </body>
  </html>
  )rawliteral";
  request->send(200, "text/html", html);
});


  // Handle registration data submission
  server.on("/register", HTTP_POST, [](AsyncWebServerRequest *request){
    String student_id, name, student_class, emergency_contact, nickname, balance, pin;

    // Get form data
    if (request->hasParam("student_id", true)) {
      student_id = request->getParam("student_id", true)->value();
    }
    if (request->hasParam("name", true)) {
      name = request->getParam("name", true)->value();
    }
    if (request->hasParam("class", true)) {
      student_class = request->getParam("class", true)->value();
    }
    if (request->hasParam("emergency_contact", true)) {
      emergency_contact = request->getParam("emergency_contact", true)->value();
    }
    if (request->hasParam("nickname", true)) {
      nickname = request->getParam("nickname", true)->value();
    }
    if (request->hasParam("balance", true)) {
      balance = request->getParam("balance", true)->value();
    }
    if (request->hasParam("pin", true)) {
      pin = request->getParam("pin", true)->value();  // Get the pin
    }


    // Check if the student ID already exists in the SD card
    bool idExists = false;
    File dataFile = SD.open("/students.csv", FILE_READ);
    while (dataFile.available()) {
      String line = dataFile.readStringUntil('\n');
      int index1 = line.indexOf(',');
      String existing_student_id = line.substring(0, index1);

      if (existing_student_id == student_id) {
        idExists = true;
        break;  // Exit the loop once the ID is found
      }
    }
    dataFile.close();

// If ID already exists, show validation message
if (idExists) {
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Duplicate ID</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background-color: #024950;
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        max-width: 500px;
        text-align: center;
      }
      h1 {
        color: #FF6B6B;
        margin-bottom: 15px;
      }
      p {
        font-size: 18px;
        margin-bottom: 25px;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s, transform 0.2s;
        display: inline-block;
      }
      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>⚠ Student ID Already Exists</h1>
      <p>The Student ID <strong>)rawliteral" + student_id + R"rawliteral(</strong> is already registered.</p>
      <a href='/register'>Go back to Registration</a>
    </div>
  </body>
  </html>
  )rawliteral";
  blink(RED_LED);          // 🔴 flashes once
  request->send(200, "text/html", html);
  return;
}

   // Store data in CSV format on SD card
    File dataFileAppend = SD.open("/students.csv", FILE_APPEND);
    if (dataFileAppend) {
      dataFileAppend.print(student_id);
      dataFileAppend.print(",");
      dataFileAppend.print(name);
      dataFileAppend.print(",");
      dataFileAppend.print(student_class);
      dataFileAppend.print(",");
      dataFileAppend.print(emergency_contact);
      dataFileAppend.print(",");
      dataFileAppend.print(nickname);
      dataFileAppend.print(",");
      dataFileAppend.print(balance);
      dataFileAppend.print(",");
      dataFileAppend.println(pin);  // Save pin to CSV
      dataFileAppend.close();
      blink(GREEN_LED);  
      Serial.println("Student registered and saved to SD card");

      // Response back to user
String html = R"rawliteral(
<!DOCTYPE html>
<html lang='en'>
<head>
  <meta charset='UTF-8'>
  <title>Registration Successful</title>
  <style>
    body {
      margin: 0;
      font-family: 'Segoe UI', sans-serif;
      background-color: #003135;
      color: #AFDDE5;
      display: flex;
      justify-content: center;
      align-items: center;
      height: 100vh;
    }
    .container {
      background: linear-gradient(135deg, #024950, #066d75);
      padding: 30px 40px;
      border-radius: 15px;
      box-shadow: 0 8px 16px rgba(0,0,0,0.4);
      max-width: 500px;
      text-align: center;
    }
    h1 {
      color: #0FA4AF;
      margin-bottom: 15px;
    }
    p {
      font-size: 16px;
      margin: 8px 0;
    }
    p.emergency {
      background: none;
      padding: 0;
      margin-top: 8px;
      color: #AFDDE5;
    }
    a {
      text-decoration: none;
      color: #fff;
      background-color: #964734;
      padding: 10px 20px;
      border-radius: 6px;
      transition: background-color 0.3s, transform 0.2s;
      display: inline-block;
      margin-top: 20px;
    }
    a:hover {
      background-color: #0FA4AF;
      transform: scale(1.05);
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>🎉 Registration Successful!</h1>
    <p><strong>Student ID:</strong> )rawliteral" + student_id + R"rawliteral(</p>
    <p><strong>Name:</strong> )rawliteral" + name + R"rawliteral(</p>
    <p><strong>Class:</strong> )rawliteral" + student_class + R"rawliteral(</p>
    <p class="emergency"><strong>Emergency Contact:</strong> )rawliteral" + emergency_contact + R"rawliteral(</p>
    <p><strong>Nickname:</strong> )rawliteral" + nickname + R"rawliteral(</p>
    <p><strong>Balance:</strong> RM )rawliteral" + balance + R"rawliteral(</p>
    <p><strong>PIN:</strong> )rawliteral" + pin + R"rawliteral(</p>
    <a href='/'>Go back to Main Page</a>
  </div>
</body>
</html>
)rawliteral";

      request->send(200, "text/html", html);
    } else {
      Serial.println("Error opening file for writing");
      blink(RED_LED);          // 🔴 flashes once
      request->send(500, "text/html", "<html><body><h1>Error saving data</h1></body></html>");
    }
  });

  // Handle RFID scan request
  server.on("/scan", HTTP_GET, [](AsyncWebServerRequest *request){
    Serial.println("Requesting RFID scan...");

    // Send command to Arduino Nano to scan the RFID card
    mySerial.println("SCAN");
    Serial.println("Sent 'SCAN' to Arduino Nano");

    // Wait for RFID data from the Nano
    String rfidData = "";
    while (mySerial.available() == 0) {
      // Wait until we get data
    }

    // Read the RFID data from the Nano
    rfidData = mySerial.readString();
    rfidData.trim();  // Remove any extra whitespace or newlines

    // Debug: print the received RFID data
    Serial.print("Received RFID Data: ");
    Serial.println(rfidData);

    // Set the scanned RFID data to the global variable
    scannedRFID = rfidData;

    // Send the RFID data back to the client (browser)
    request->send(200, "text/plain", scannedRFID);
  });

// Serve the list of registered students with Edit/Delete actions
  server.on("/list", HTTP_GET, [](AsyncWebServerRequest *request){
  File dataFile = SD.open("/students.csv");

  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Registered Students</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        padding: 40px 20px;
      }
      .container {
        background: linear-gradient(135deg, #024950, #066d75);
        padding: 30px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.3);
        width: 95%;
        max-width: 1100px;
      }
      h1 {
        text-align: center;
        color: #0FA4AF;
        margin-bottom: 20px;
      }
      table {
        width: 100%;
        border-collapse: collapse;
        margin-top: 15px;
      }
      th, td {
        border: 1px solid #2e7a83;
        padding: 12px 10px;
        text-align: center;
      }
      th {
        background-color: #035E6B;
        color: #fff;
      }
      tr:nth-child(even) {
        background-color: #014246;
      }
      tr:nth-child(odd) {
        background-color: #023b3f;
      }
      a.button {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 6px 12px;
        border-radius: 5px;
        margin: 2px;
        display: inline-block;
        transition: background-color 0.3s ease;
      }
      a.button:hover {
        background-color: #0FA4AF;
      }
      .back-link {
        margin-top: 20px;
        display: block;
        text-align: center;
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 8px;
        width: fit-content;
        margin-left: auto;
        margin-right: auto;
      }
      .back-link:hover {
        background-color: #0FA4AF;
      }
       a[href^="tel"] {
    color: inherit;
    text-decoration: none;
    pointer-events: none;
    cursor: default;
  }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>Registered Students</h1>
      <table>
        <tr><th>Student ID</th><th>Name</th><th>Class</th><th>Emergency Contact</th><th>Nickname</th><th>Balance</th><th>PIN</th><th>Actions</th></tr>
  )rawliteral";

  if (dataFile) {
    while (dataFile.available()) {
      String line = dataFile.readStringUntil('\n');
      int index1 = line.indexOf(',');
      int index2 = line.indexOf(',', index1 + 1);
      int index3 = line.indexOf(',', index2 + 1);
      int index4 = line.indexOf(',', index3 + 1);
      int index5 = line.indexOf(',', index4 + 1);
      int index6 = line.indexOf(',', index5 + 1);

      String student_id = line.substring(0, index1);
      String name = line.substring(index1 + 1, index2);
      String student_class = line.substring(index2 + 1, index3);
      String emergency_contact = line.substring(index3 + 1, index4);
      String nickname = line.substring(index4 + 1, index5);
      String balance = line.substring(index5 + 1, index6);
      String pin = line.substring(index6 + 1);

      html += "<tr><td>" + student_id + "</td><td>" + name + "</td><td>" + student_class + "</td><td>" + emergency_contact + "</td><td>" + nickname + "</td><td>" + balance + "</td><td>" + pin + "</td>";
      html += "<td><a class='button' href='/edit?id=" + student_id + "'>Edit</a> <a class='button' href='/delete?id=" + student_id + "'>Delete</a></td></tr>";
    }
    dataFile.close();
  } else {
    html += "<tr><td colspan='8'>No students registered yet.</td></tr>";
  }

  html += R"rawliteral(
      </table>
      <a class='back-link' href='/'>Back to Main Page</a>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});


 // Edit student data
server.on("/edit", HTTP_GET, [](AsyncWebServerRequest *request){
  String student_id = request->getParam("id")->value();
  File dataFile = SD.open("/students.csv");
  String studentData;
  
  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    if (line.startsWith(student_id)) {
      studentData = line;
      break;
    }
  }
  dataFile.close();

  int index1 = studentData.indexOf(',');
  int index2 = studentData.indexOf(',', index1 + 1);
  int index3 = studentData.indexOf(',', index2 + 1);
  int index4 = studentData.indexOf(',', index3 + 1);
  int index5 = studentData.indexOf(',', index4 + 1);
  int index6 = studentData.indexOf(',', index5 + 1);

  String name = studentData.substring(index1 + 1, index2);
  String student_class = studentData.substring(index2 + 1, index3);
  String emergency_contact = studentData.substring(index3 + 1, index4);
  String nickname = studentData.substring(index4 + 1, index5);
  String balance = studentData.substring(index5 + 1, index6);
  String pin = studentData.substring(index6 + 1);

  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Edit Student</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background: linear-gradient(135deg, #024950, #012A2D);
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        width: 90%;
        max-width: 500px;
      }
      h1 {
        text-align: center;
        color: #0FA4AF;
        margin-bottom: 20px;
      }
      form {
        display: flex;
        flex-direction: column;
      }
      input[type='text'],
      input[type='number'],
      input[type='password'] {
        padding: 10px;
        margin: 8px 0;
        border: none;
        border-radius: 6px;
        background-color: #E0F7FA;
        color: #003135;
        font-size: 16px;
      }
      input[type='submit'] {
        margin-top: 12px;
        background-color: #964734;
        color: white;
        border: none;
        padding: 12px;
        font-size: 16px;
        border-radius: 6px;
        cursor: pointer;
        transition: background-color 0.3s, transform 0.2s;
      }
      input[type='submit']:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
      a {
        text-align: center;
        display: block;
        margin-top: 15px;
        color: #AFDDE5;
        text-decoration: none;
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>Edit Student</h1>
      <form action='/update' method='POST'>
        <input type='text' name='student_id' value=')rawliteral" + student_id + R"rawliteral(' readonly>
        <input type='text' name='name' value=')rawliteral" + name + R"rawliteral(' required>
        <input type='text' name='class' value=')rawliteral" + student_class + R"rawliteral(' required>
        <input type='text' name='emergency_contact' value=')rawliteral" + emergency_contact + R"rawliteral(' required>
        <input type='text' name='nickname' value=')rawliteral" + nickname + R"rawliteral(' required>
        <input type='number' name='balance' step='any' value=')rawliteral" + balance + R"rawliteral(' required>
        <input type='password' name='pin' value=')rawliteral" + pin + R"rawliteral(' required>
        <input type='submit' value='Save Changes'>
      </form>
      <a href='/list'>← Back to Student List</a>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

 // Update student data
server.on("/update", HTTP_POST, [](AsyncWebServerRequest *request){
  String student_id = request->getParam("student_id", true)->value();
  String name = request->getParam("name", true)->value();
  String student_class = request->getParam("class", true)->value();
  String emergency_contact = request->getParam("emergency_contact", true)->value();
  String nickname = request->getParam("nickname", true)->value();
  String balance = request->getParam("balance", true)->value();
  String pin = request->getParam("pin", true)->value();

  // Read and update file
  File dataFile = SD.open("/students.csv", FILE_READ);
  String allData = "";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    if (line.startsWith(student_id)) {
      line = student_id + "," + name + "," + student_class + "," + emergency_contact + "," + nickname + "," + balance + "," + pin;
    }
    allData += line + "\n";
  }
  dataFile.close();

  File writeFile = SD.open("/students.csv", FILE_WRITE);
  writeFile.print(allData);
  writeFile.close();

  blink(GREEN_LED); 

  // Send styled confirmation page
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Update Successful</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background: linear-gradient(135deg, #024950, #012A2D);
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        max-width: 500px;
        width: 90%;
        text-align: center;
      }
      h1 {
        color: #0FA4AF;
        margin-bottom: 15px;
      }
      p {
        font-size: 16px;
        margin: 8px 0;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s, transform 0.2s;
        display: inline-block;
        margin-top: 20px;
      }
      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>✅ Student Updated Successfully!</h1>
      <p><strong>Student ID:</strong> )rawliteral" + student_id + R"rawliteral(</p>
      <a href='/list'>Back to Student List</a>
    </div>
  </body>
  </html>
  )rawliteral";

  

  request->send(200, "text/html", html);
});

server.on("/delete", HTTP_GET, [](AsyncWebServerRequest *request){
  String student_id = request->getParam("id")->value();

  // Read the existing file and remove the student
  File dataFile = SD.open("/students.csv", FILE_READ);
  String allData = "";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    if (!line.startsWith(student_id)) {
      allData += line + "\n";
    }
  }
  dataFile.close();

  // Write the updated data back to the file
  File writeFile = SD.open("/students.csv", FILE_WRITE);
  writeFile.print(allData);
  writeFile.close();

  // Styled confirmation response
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Deletion Successful</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background: linear-gradient(135deg, #024950, #012A2D);
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        text-align: center;
        max-width: 500px;
        width: 90%;
      }
      h1 {
        color: #0FA4AF;
        margin-bottom: 15px;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s, transform 0.2s;
        display: inline-block;
        margin-top: 20px;
      }
      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>🗑️ Student Deleted Successfully!</h1>
      <a href='/list'>Back to Student List</a>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

  // Serve the page with the list of available images
server.on("/food-images", HTTP_GET, [](AsyncWebServerRequest *request){
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Food Image List</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        padding: 40px 20px;
        flex-direction: column;
      }
      .container {
        background: linear-gradient(135deg, #024950, #012A2D);
        padding: 30px;
        border-radius: 12px;
        max-width: 900px;
        width: 100%;
        box-shadow: 0 8px 16px rgba(0,0,0,0.3);
      }
      h1 {
        text-align: center;
        color: #0FA4AF;
        margin-bottom: 20px;
      }
      .image-list {
        display: grid;
        grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
        gap: 20px;
      }
      .image-item {
        background-color: #024950;
        padding: 10px;
        border-radius: 10px;
        text-align: center;
        transition: transform 0.2s;
        box-shadow: 0 4px 8px rgba(0,0,0,0.2);
      }
      .image-item:hover {
        transform: scale(1.05);
      }
      .image-item img {
        width: 100%;
        max-width: 160px;
        height: 160px;
        object-fit: cover;
        border-radius: 8px;
        margin-bottom: 8px;
      }
      .image-item a {
        color: #AFDDE5;
        text-decoration: none;
        font-size: 14px;
        display: block;
      }
      .back {
        margin-top: 30px;
        text-align: center;
      }
      .back a {
        text-decoration: none;
        background-color: #964734;
        color: #fff;
        padding: 10px 20px;
        border-radius: 8px;
        transition: background-color 0.3s;
      }
      .back a:hover {
        background-color: #0FA4AF;
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>📷 Food Images</h1>
      <div class='image-list'>
  )rawliteral";

  File dir = SD.open("/Food Picture");
  if (dir) {
    while (true) {
      File entry = dir.openNextFile();
      if (!entry) break;

      String filename = entry.name();
      if (filename.endsWith(".jpg") || filename.endsWith(".png")) {
        html += "<div class='image-item'>";
        html += "<img src='/food-image?name=" + filename + "' alt='" + filename + "'>";
        html += "<a href='/food-image?name=" + filename + "'>" + filename + "</a>";
        html += "</div>";
      }
      entry.close();
    }
    dir.close();
  } else {
    html += "<p style='text-align:center;'>⚠️ Error accessing Food Picture folder.</p>";
  }

  html += R"rawliteral(
      </div>
      <div class='back'>
        <a href='/'>⬅️ Back to Home</a>
      </div>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

  // Serve the image from the "Food Picture" folder
  server.on("/food-image", HTTP_GET, [](AsyncWebServerRequest *request){
    String image_name = request->getParam("name")->value();  // Get the image name from the URL
    String filePath = "/Food Picture/" + image_name;  // Construct the file path

    File file = SD.open(filePath, FILE_READ);
    if (file) {
      // Send the image file to the client (browser)
      request->send(SD, filePath, "image/jpeg");  // Use SD card and file path here
      file.close();
    } else {
      // If the file is not found, send a placeholder image or error message
      request->send(404, "text/plain", "Image not found.");
    }
  });

  // Serve the food registration form
server.on("/food-register", HTTP_GET, [](AsyncWebServerRequest *request){
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Food Registration</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #003135;
        color: #AFDDE5;
        display: flex;
        justify-content: center;
        align-items: center;
        padding: 50px 20px;
        flex-direction: column;
      }
      .container {
        background: linear-gradient(135deg, #024950, #012A2D);
        padding: 40px;
        border-radius: 12px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
        max-width: 500px;
        width: 100%;
      }
      h1 {
        color: #0FA4AF;
        margin-bottom: 20px;
        text-align: center;
      }
      input[type='text'],
      input[type='number'] {
        width: 100%;
        padding: 10px;
        margin: 10px 0 20px;
        border: none;
        border-radius: 6px;
        background-color: #f0f0f0;
        color: #333;
        font-size: 16px;
      }
      input[type='submit'] {
        background-color: #964734;
        color: #fff;
        padding: 12px 20px;
        border: none;
        border-radius: 8px;
        cursor: pointer;
        width: 100%;
        font-size: 16px;
        transition: background-color 0.3s, transform 0.2s;
      }
      input[type='submit']:hover {
        background-color: #0FA4AF;
        transform: scale(1.03);
      }
      .back-button {
  display: inline-block;
  margin-top: 20px;
  padding: 10px 20px;
  background: linear-gradient(135deg, #964734, #0FA4AF);
  color: #fff;
  text-decoration: none;
  border-radius: 8px;
  box-shadow: 0 4px 8px rgba(0, 0, 0, 0.2);
  font-weight: bold;
  transition: background 0.3s, transform 0.2s;
}
.back-button:hover {
  background: linear-gradient(135deg, #0FA4AF, #964734);
  transform: scale(1.05);
}
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>🍔 Food Registration</h1>
      <form action='/food-register' method='POST'>
        <label>Food Name:</label>
        <input type='text' name='food_name' required>
        <label>Price:</label>
        <input type='number' name='price' step='any' required>
        <label>Image Name (e.g., roti.jpg):</label>
        <input type='text' name='image_name' required>
        <input type='submit' value='Register Food'>
      </form>
      <a href='/' class='back-button'>⬅️ Back to Main Page</a>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

  // Handle food registration data submission
 server.on("/food-register", HTTP_POST, [](AsyncWebServerRequest *request){
  String food_name, price, image_name;

  if (request->hasParam("food_name", true)) {
    food_name = request->getParam("food_name", true)->value();
  }
  if (request->hasParam("price", true)) {
    price = request->getParam("price", true)->value();
  }
  if (request->hasParam("image_name", true)) {
    image_name = request->getParam("image_name", true)->value();
  }

  File dataFile = SD.open("/food.csv", FILE_APPEND);
  if (dataFile) {
    dataFile.print(food_name);
    dataFile.print(",");
    dataFile.print(price);
    dataFile.print(",");
    dataFile.println(image_name);
    dataFile.close();

    blink(GREEN_LED); 
    
    String html = R"rawliteral(
    <!DOCTYPE html>
    <html lang='en'>
    <head>
      <meta charset='UTF-8'>
      <title>Food Registration Successful</title>
      <style>
        body {
          margin: 0;
          font-family: 'Segoe UI', sans-serif;
          background-color: #003135;
          color: #AFDDE5;
          display: flex;
          justify-content: center;
          align-items: center;
          padding: 50px 20px;
          flex-direction: column;
        }
        .container {
          background: linear-gradient(135deg, #024950, #012A2D);
          padding: 30px 40px;
          border-radius: 15px;
          box-shadow: 0 8px 16px rgba(0,0,0,0.4);
          max-width: 600px;
          text-align: center;
        }
        h1 {
          color: #0FA4AF;
          margin-bottom: 20px;
        }
        p {
          font-size: 16px;
          margin: 10px 0;
        }
        img {
          margin-top: 15px;
          width: 250px;
          height: 250px;
          object-fit: cover;
          border-radius: 12px;
          box-shadow: 0 6px 12px rgba(0,0,0,0.3);
        }
        a {
          display: inline-block;
          margin-top: 25px;
          background-color: #964734;
          color: white;
          padding: 10px 20px;
          border-radius: 8px;
          text-decoration: none;
          transition: background-color 0.3s, transform 0.2s;
        }
        a:hover {
          background-color: #0FA4AF;
          transform: scale(1.05);
        }
      </style>
    </head>
    <body>
      <div class='container'>
        <h1>✅ Food Registered!</h1>
        <p><strong>Food Name:</strong> )rawliteral" + food_name + R"rawliteral(</p>
        <p><strong>Price:</strong> RM )rawliteral" + price + R"rawliteral(</p>
        <p><strong>Image Name:</strong> )rawliteral" + image_name + R"rawliteral(</p>
        <p>📂 Make sure the image is placed in the 'Food Picture' folder on the SD card.</p>
        <img src='/food-image?name=)rawliteral" + image_name + R"rawliteral(' alt='Food Image'>
        <br><a href='/'>⬅️ Back to Main Page</a>
      </div>
    </body>
    </html>
    )rawliteral";

    request->send(200, "text/html", html);
  } else {
    Serial.println("Error opening file for writing");
    blink(RED_LED);          // 🔴 flashes once
    request->send(500, "text/html", "<html><body><h1>Error saving food data</h1></body></html>");
  }
});

  // Serve the Buying Page where food is displayed and can be added to the cart
server.on("/buy", HTTP_GET, [](AsyncWebServerRequest *request){
  String html = "<html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<title>Buy Food</title>";
  html += "<style>";
  html += "body { font-family: 'Segoe UI', sans-serif; background-color: #003135; color: #F9F9F9; padding: 30px; margin: 0; }";
  html += "h1 { text-align: center; color: #AFDDE5; margin-bottom: 20px; }";
  html += ".container { display: grid; grid-template-columns: repeat(auto-fit, minmax(250px, 1fr)); gap: 20px; padding: 20px; }";
  html += ".food-item { background: linear-gradient(to bottom, #024950, #013C3F); border-radius: 12px; padding: 15px; text-align: center; box-shadow: 0 4px 10px rgba(0,0,0,0.4); }";
  html += ".food-item img { width: 200px; height: 200px; object-fit: cover; border-radius: 8px; margin-bottom: 10px; }";
  html += ".food-item strong { display: block; font-size: 20px; margin-bottom: 8px; color: #AFDDE5; }";
  html += ".food-item form input[type='submit'] { background-color: #964734; color: #fff; padding: 8px 16px; border: none; border-radius: 6px; cursor: pointer; transition: background 0.3s; }";
  html += ".food-item form input[type='submit']:hover { background-color: #0FA4AF; }";
  html += ".cart { background-color: #024950; border-radius: 12px; padding: 20px; margin-top: 30px; color: #F9F9F9; box-shadow: 0 4px 12px rgba(0,0,0,0.3); }";
  html += ".cart h2, .cart p { margin: 10px 0; color: #AFDDE5; }";
  html += "button { background-color: #964734; color: #fff; padding: 6px 12px; border: none; border-radius: 5px; cursor: pointer; }";
  html += "button:hover { background-color: #0FA4AF; }";
  html += ".cart-highlight {";
  html += "  animation: cartFlash 0.4s ease-in-out;";
  html += "}";
  html += "@keyframes cartFlash {";
  html += "  0% { background-color: rgba(15, 164, 175, 0.2); }";
  html += "  100% { background-color: transparent; }";
  html += "}";
  html += "</style>";
  html += "</head><body>";
  html += "<h1>Buy Food</h1>";


    // List all food items available for purchase
    File dataFile = SD.open("/food.csv");
    if (dataFile) {
      html += "<div class='container'>";  // Start of the grid container
      while (dataFile.available()) {
        String line = dataFile.readStringUntil('\n');
        int index1 = line.indexOf(',');
        int index2 = line.indexOf(',', index1 + 1);
        int index3 = line.indexOf(',', index2 + 1);

        String food_name = line.substring(0, index1);
        String price_str = line.substring(index1 + 1, index2);
        String image_name = line.substring(index2 + 1, index3);

        float price = price_str.toFloat();  // Convert price to float

        // Display each food item in the grid
        html += "<div class='food-item'>";
        html += "<strong>" + food_name + "</strong><br>";
        html += "Price: RM" + String(price) + "<br>";
        html += "<img src='/food-image?name=" + image_name + "' alt='" + food_name + "'><br>";
        html += "<form class='add-to-cart-form'>";
        html += "<input type='hidden' name='food_name' value='" + food_name + "'>";
        html += "<input type='hidden' name='price' value='" + String(price) + "'>";  // Include price in form
        html += "<input type='submit' value='Add to Cart'>";
        html += "</form>";
        html += "</div>";  // End of the food item div
      }
      html += "</div>";  // End of the container div
      dataFile.close();
    } else {
      html += "<p>Error accessing food data.</p>";
    }

    // Display Cart
html += "<div class='cart cart-highlight' id='cart'>";
html += generateCartHTML();
html += "</div>";


    // Add AJAX to submit the form without reloading the page
// Add AJAX to submit the form without reloading the page
html += "<script>";
html += "document.querySelectorAll('.add-to-cart-form').forEach(form => {";
html += "  form.addEventListener('submit', function(e) {";
html += "    e.preventDefault();";
html += "    const formData = new FormData(form);";
html += "    fetch('/add-to-cart', { method: 'POST', body: formData })";
html += "      .then(res => res.text())";
html += "      .then(html => {";
html += "        const cart = document.getElementById('cart');";
html += "        cart.innerHTML = html;";
html += "        cart.classList.add('cart-highlight');";  // Add animation class
html += "        setTimeout(() => cart.classList.remove('cart-highlight'), 300);";
html += "      });";
html += "  });";
html += "});";

html += "function adjustQuantity(foodName, action) {";
html += "  fetch('/adjust-quantity', {";
html += "    method: 'POST',";
html += "    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },";
html += "    body: `food_name=${encodeURIComponent(foodName)}&action=${action}`";
html += "  })";
html += "  .then(res => res.text())";
html += "  .then(html => {";
html += "    const cart = document.getElementById('cart');";
html += "    cart.innerHTML = html;";
html += "    cart.classList.add('cart-highlight');";
html += "    setTimeout(() => cart.classList.remove('cart-highlight'), 300);";
html += "  });";
html += "}";

html += "function clearCart() {";
html += "  fetch('/clear-cart', { method: 'POST' })";
html += "    .then(response => response.text())";
html += "    .then(data => { document.getElementById('cart').innerHTML = data; });";
html += "}";

html += "</script>";

    request->send(200, "text/html", html);
  });

  // Handle adding food to the cart
  server.on("/add-to-cart", HTTP_POST, [](AsyncWebServerRequest *request){
    String food_name;
    float price;

    if (request->hasParam("food_name", true)) {
      food_name = request->getParam("food_name", true)->value();
    }
    if (request->hasParam("price", true)) {
      price = request->getParam("price", true)->value().toFloat();
    }

    // Check if the food is already in the cart
    bool found = false;
    for (size_t i = 0; i < cartItems.size(); i++) {
      if (cartItems[i].food_name == food_name) {
        cartItems[i].quantity++;  // Increment the quantity if food is already in the cart
        found = true;
        break;
      }
    }

    // If not found, add it to the cart
    if (!found) {
      CartItem newItem = {food_name, 1, price};
      cartItems.push_back(newItem);
    }

    // Return updated cart content as a response (without redirecting)
String html = generateCartHTML();
request->send(200, "text/html", html);
});


server.on("/adjust-quantity", HTTP_POST, [](AsyncWebServerRequest *request){
  String food_name, action;
  if (request->hasParam("food_name", true)) {
    food_name = request->getParam("food_name", true)->value();
  }
  if (request->hasParam("action", true)) {
    action = request->getParam("action", true)->value();
  }

  for (size_t i = 0; i < cartItems.size(); i++) {
    if (cartItems[i].food_name == food_name) {
      if (action == "minus") {
        cartItems[i].quantity--;
        if (cartItems[i].quantity <= 0) {
          cartItems.erase(cartItems.begin() + i);  // Remove item if quantity is 0
        }
      }
      break;
    }
  }

  String html = generateCartHTML();
request->send(200, "text/html", html);

});

server.on("/payment", HTTP_GET, [](AsyncWebServerRequest *request){
  mySerial.println("PAYMENT");
  Serial.println("Sent 'PAYMENT' to Nano. Waiting for UID...");

  while (mySerial.available() == 0) {}
  String uid = mySerial.readStringUntil('\n');
  uid.trim();

  if (uid.length() < 9) {
    Serial.println(uid);
    String redirectUrl = "/student-info?uid=" + uid;

    String html = R"rawliteral(
      <!DOCTYPE html>
      <html>
      <head>
        <meta charset='UTF-8'>
        <meta name='viewport' content='width=device-width, initial-scale=1.0'>
        <style>
          body {
            margin: 0;
            font-family: 'Segoe UI', sans-serif;
            background-color: #003135;
            color: #AFDDE5;
            display: flex;
            justify-content: center;
            align-items: center;
            height: 100vh;
          }
          .container {
            background: linear-gradient(to right, #024950, #003135);
            padding: 30px 40px;
            border-radius: 12px;
            box-shadow: 0 8px 16px rgba(0, 0, 0, 0.4);
            text-align: center;
          }
          h2 {
            color: #0FA4AF;
          }
        </style>
      </head>
      <body>
        <div class='container'>
          <h2>Redirecting...</h2>
          <p>Please wait while we process the student info.</p>
        </div>
        <script>
          setTimeout(function() {
            window.location.href = ')rawliteral" + redirectUrl + R"rawliteral(';
          }, 1000);
        </script>
      </body>
      </html>
    )rawliteral";

    request->send(200, "text/html", html);
  } else {
    String html = R"rawliteral(
      <!DOCTYPE html>
      <html>
      <head>
        <meta charset='UTF-8'>
        <style>
          body {
            background-color: #003135;
            color: #F9F9F9;
            font-family: 'Segoe UI', sans-serif;
            display: flex;
            justify-content: center;
            align-items: center;
            height: 100vh;
          }
          .container {
            background-color: #964734;
            padding: 20px 30px;
            border-radius: 10px;
            color: #fff;
            box-shadow: 0 4px 10px rgba(0, 0, 0, 0.4);
            text-align: center;
          }
        </style>
      </head>
      <body>
        <div class='container'>
          <h2>⚠ Invalid UID</h2>
          <p>The scanned UID is not valid. Please try again.</p>
          <a href='/buy' style='text-decoration: none; color: #fff; background-color: #0FA4AF; padding: 10px 20px; border-radius: 6px; display: inline-block; margin-top: 15px;'>Back to Buy Page</a>
        </div>
      </body>
      </html>
    )rawliteral";
blink(RED_LED);
    request->send(200, "text/html", html);
  }
});

 server.on("/student-info", HTTP_GET, [](AsyncWebServerRequest *request){
    if (!request->hasParam("uid")) {
      request->send(400, "text/html", "<html><body><h1>Bad Request: UID missing</h1></body></html>");
      return;
    }

    String uid = request->getParam("uid")->value();
    File dataFile = SD.open("/students.csv", FILE_READ);
    bool found = false;
    String name, student_class, balance;

    while (dataFile.available()) {
      String line = dataFile.readStringUntil('\n');
      int index1 = line.indexOf(',');
      if (line.substring(0, index1) == uid) {
        int index2 = line.indexOf(',', index1 + 1);
        int index3 = line.indexOf(',', index2 + 1);
        int index4 = line.indexOf(',', index3 + 1);
        int index5 = line.indexOf(',', index4 + 1);
        int index6 = line.indexOf(',', index5 + 1);

        name = line.substring(index1 + 1, index2);
        student_class = line.substring(index2 + 1, index3);
        balance = line.substring(index5 + 1, index6);

        found = true;
        break;
      }
    }
    dataFile.close();

    if (found) {
      float balanceAmount = balance.toFloat();

      if (lastPurchaseTotal > balanceAmount) {
        // Payment failed
        lastPurchaseTotal = 0.0;
        cartItems.clear();
 String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <style>
      body {
        background-color: #003135;
        color: #AFDDE5;
        font-family: 'Segoe UI', sans-serif;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .container {
        background: linear-gradient(to right, #024950, #003135);
        padding: 30px 40px;
        border-radius: 12px;
        text-align: center;
        box-shadow: 0 8px 16px rgba(0,0,0,0.4);
      }
      h2 {
        color: #E94560;
        margin-bottom: 15px;
      }
      p {
        font-size: 16px;
      }
      a {
        display: inline-block;
        margin-top: 20px;
        padding: 10px 20px;
        background-color: #0FA4AF;
        color: #fff;
        border-radius: 6px;
        text-decoration: none;
        transition: background-color 0.3s;
      }
      a:hover {
        background-color: #097a88;
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h2>❌ Payment Failed</h2>
      <p>Insufficient balance for this transaction.</p>
      <a href='/buy'>Back to Buy Page</a>
    </div>
  </body>
  </html>
  )rawliteral";
blink(RED_LED);
  request->send(200, "text/html", html);
  return;
}

String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Student Info</title>
    <style>
      body {
        background-color: #003135;
        color: #AFDDE5;
        font-family: 'Segoe UI', sans-serif;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .container {
        background: linear-gradient(to bottom right, #024950, #003135);
        padding: 30px 40px;
        border-radius: 14px;
        box-shadow: 0 6px 14px rgba(0,0,0,0.4);
        width: 90%;
        max-width: 500px;
        text-align: center;
      }
      h2 {
        color: #E94560;
        margin-bottom: 15px;
      }
      p {
        margin: 8px 0;
        font-size: 16px;
      }
      form input[type="password"] {
        padding: 8px;
        width: 80%;
        margin-top: 10px;
        border-radius: 6px;
        border: none;
        outline: none;
      }
      form input[type="submit"] {
        margin-top: 15px;
        padding: 10px 20px;
        background-color: #964734;
        color: #fff;
        border: none;
        border-radius: 6px;
        cursor: pointer;
        transition: background-color 0.3s;
      }
      form input[type="submit"]:hover {
        background-color: #0FA4AF;
      }
      a {
        display: inline-block;
        margin-top: 18px;
        background-color: #0FA4AF;
        color: white;
        padding: 8px 16px;
        border-radius: 6px;
        text-decoration: none;
      }
      a:hover {
        background-color: #097a88;
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h2>Student Info</h2>
      <p><strong>ID:</strong> )rawliteral" + uid + R"rawliteral(</p>
      <p><strong>Name:</strong> )rawliteral" + name + R"rawliteral(</p>
      <p><strong>Class:</strong> )rawliteral" + student_class + R"rawliteral(</p>
      <p><strong>Balance:</strong> RM )rawliteral" + balance + R"rawliteral(</p>
      <p><strong>Total Purchase:</strong> RM )rawliteral" + String(lastPurchaseTotal, 2) + R"rawliteral(</p>
      <form action='/verify-pin' method='POST'>
        <input type='hidden' name='uid' value=')rawliteral" + uid + R"rawliteral('>
        <input type='password' name='pin' placeholder='Enter PIN' required><br>
        <input type='submit' value='Confirm Payment'>
      </form>
      <a href='/buy'>Cancel</a>
    </div>
  </body>
  </html>
  )rawliteral";
blink(GREEN_LED);
  request->send(200, "text/html", html);

} else {
  // UID not found
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Student Not Found</title>
    <style>
      body {
        background-color: #003135;
        color: #AFDDE5;
        font-family: 'Segoe UI', sans-serif;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .container {
        background: linear-gradient(to bottom right, #024950, #003135);
        padding: 30px 40px;
        border-radius: 14px;
        box-shadow: 0 6px 14px rgba(0,0,0,0.4);
        width: 90%;
        max-width: 500px;
        text-align: center;
      }
      h2 {
        color: #E94560;
        margin-bottom: 15px;
      }
      p {
        font-size: 16px;
      }
      a {
        display: inline-block;
        margin-top: 18px;
        background-color: #0FA4AF;
        color: white;
        padding: 8px 16px;
        border-radius: 6px;
        text-decoration: none;
      }
      a:hover {
        background-color: #097a88;
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h2>Student Not Found</h2>
      <p>The scanned ID (<strong>)rawliteral" + uid + R"rawliteral()</strong>) is not registered.</p>
      <a href='/register'>Go to Registration</a>
    </div>
  </body>
  </html>
  )rawliteral";
blink(RED_LED);
  request->send(200, "text/html", html);
}
  });

  server.on("/verify-pin", HTTP_POST, [](AsyncWebServerRequest *request){
  String uid, enteredPin;

  if (request->hasParam("uid", true)) {
    uid = request->getParam("uid", true)->value();
  }
  if (request->hasParam("pin", true)) {
    enteredPin = request->getParam("pin", true)->value();
  }

  File dataFile = SD.open("/students.csv", FILE_READ);
  String updatedData = "";
  bool matchFound = false, pinCorrect = false;
  String name, student_class, balanceStr, pin;
  float balance;

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    int index1 = line.indexOf(',');
    String lineUID = line.substring(0, index1);

    if (lineUID == uid) {
      int index2 = line.indexOf(',', index1 + 1);
      int index3 = line.indexOf(',', index2 + 1);
      int index4 = line.indexOf(',', index3 + 1);
      int index5 = line.indexOf(',', index4 + 1);
      int index6 = line.indexOf(',', index5 + 1);

      name = line.substring(index1 + 1, index2);
      student_class = line.substring(index2 + 1, index3);
      balanceStr = line.substring(index5 + 1, index6);
      pin = line.substring(index6 + 1);
      balance = balanceStr.toFloat();

      matchFound = true;

      if (enteredPin == pin) {
        pinCorrect = true;

        // Check if balance is sufficient
        if (balance >= lastPurchaseTotal) {
          float newBalance = balance - lastPurchaseTotal;


          // Rebuild the line with updated balance
          String updatedLine = uid + "," + name + "," + student_class + "," +
                               line.substring(index3 + 1, index4) + "," + // emergency contact
                               line.substring(index4 + 1, index5) + "," + // nickname
                               String(newBalance, 2) + "," + pin;
                               
          File writeFile = SD.open("/students.csv", FILE_WRITE);
writeFile.print(updatedData);
writeFile.close();
          updatedData += updatedLine + "\n";
        } else {
  // Not enough balance
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Payment Failed</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background: linear-gradient(135deg, #003135, #024950);
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.5);
        text-align: center;
        max-width: 400px;
      }
      h1 {
        color: #E94560;
        margin-bottom: 15px;
      }
      p {
        font-size: 16px;
        margin: 10px 0;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s ease, transform 0.2s;
        display: inline-block;
        margin-top: 20px;
      }
      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>Payment Failed</h1>
      <p>Insufficient balance for this purchase.</p>
      <a href='/buy'>Go Back to Buy Page</a>
    </div>
  </body>
  </html>
  )rawliteral";
blink(RED_LED);
  request->send(200, "text/html", html);
  dataFile.close();
  return;
}
      } else {
  // Incorrect PIN
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Invalid PIN</title>
    <style>
      body {
        margin: 0;
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
      }
      .container {
        background: linear-gradient(135deg, #003135, #024950);
        padding: 30px 40px;
        border-radius: 15px;
        box-shadow: 0 8px 16px rgba(0,0,0,0.5);
        text-align: center;
        max-width: 400px;
      }
      h1 {
        color: #E94560;
        margin-bottom: 15px;
      }
      p {
        font-size: 16px;
        margin: 10px 0;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s ease, transform 0.2s;
        display: inline-block;
        margin-top: 20px;
      }
      a:hover {
        background-color: #0FA4AF;
        transform: scale(1.05);
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>Invalid PIN</h1>
      <p>The PIN entered does not match our records.</p>
      <a href='/buy'>Go Back to Buy Page</a>
    </div>
  </body>
  </html>
  )rawliteral";
blink(RED_LED);
  request->send(200, "text/html", html);
  dataFile.close();
  return;
}
    } else {
      updatedData += line + "\n";  // keep other records
    }
  }
  dataFile.close();

  if (matchFound && pinCorrect) {
    // Overwrite the file with updated data
    File writeFile = SD.open("/students.csv", FILE_WRITE);
    writeFile.print(updatedData);
    writeFile.close();

    configTime(8 * 3600, 0, "pool.ntp.org");
    time_t now = time(nullptr);
    char timeBuffer[30];
    strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localtime(&now));
    String timestamp(timeBuffer);

    for (const CartItem& item : cartItems) {
      for (int i = 0; i < item.quantity; i++) {
        logTransaction(uid, item.food_name, item.price, timestamp);
      }
    }

float newBalance = balance - lastPurchaseTotal;

String html = R"rawliteral(
<!DOCTYPE html>
<html lang='en'>
<head>
  <meta charset='UTF-8'>
  <title>Payment Successful</title>
  <style>
    body {
      margin: 0;
      font-family: 'Segoe UI', sans-serif;
      background-color: #1A1A2E;
      color: #F9F9F9;
      display: flex;
      justify-content: center;
      align-items: center;
      height: 100vh;
    }
    .container {
      background: linear-gradient(135deg, #003135, #024950);
      padding: 30px 40px;
      border-radius: 15px;
      box-shadow: 0 8px 16px rgba(0,0,0,0.5);
      text-align: center;
      max-width: 500px;
    }
    h1 {
      color: #0FA4AF;
      margin-bottom: 20px;
    }
    p {
      font-size: 16px;
      margin: 10px 0;
    }
    a {
      text-decoration: none;
      color: #fff;
      background-color: #964734;
      padding: 10px 20px;
      border-radius: 6px;
      transition: background-color 0.3s ease, transform 0.2s;
      display: inline-block;
      margin-top: 20px;
    }
    a:hover {
      background-color: #0FA4AF;
      transform: scale(1.05);
    }
    .back-button {
  display: inline-block;
  margin-top: 20px;
  padding: 10px 20px;
  background: linear-gradient(135deg, #964734, #0FA4AF);
  color: #fff;
  text-decoration: none;
  border-radius: 8px;
  box-shadow: 0 4px 8px rgba(0, 0, 0, 0.2);
  font-weight: bold;
  transition: background 0.3s, transform 0.2s;
}
.back-button:hover {
  background: linear-gradient(135deg, #0FA4AF, #964734);
  transform: scale(1.05);
}

  </style>
</head>
<body>
  <div class='container'>
    <h1>✅ Payment Successful</h1>
    <p><strong>Name:</strong> )rawliteral" + name + R"rawliteral(</p>
    <p><strong>Class:</strong> )rawliteral" + student_class + R"rawliteral(</p>
    <p><strong>Previous Balance:</strong> RM )rawliteral" + String(balance, 2) + R"rawliteral(</p>
    <p><strong>Total Purchase:</strong> RM )rawliteral" + String(lastPurchaseTotal, 2) + R"rawliteral(</p>
    <p><strong>New Balance:</strong> RM )rawliteral" + String(newBalance, 2) + R"rawliteral(</p>
    <a href='/buy' class='back-button'>⬅️ Back to Buy Page</a>
  </div>
</body>
</html>
)rawliteral";
 blink(GREEN_LED);
    request->send(200, "text/html", html);
  } else {
    request->send(500, "text/html", "<html><body><h1>Unexpected Error</h1></body></html>");
  }
});

server.on("/transactions", HTTP_GET, [](AsyncWebServerRequest *request){
  File dataFile = SD.open("/students.csv");
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Transaction Records</title>
    <style>
      body {
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        padding: 40px 20px;
        margin: 0;
      }
      .container {
        background: linear-gradient(145deg, #003135, #024950);
        padding: 30px;
        border-radius: 12px;
        max-width: 800px;
        margin: 0 auto;
        box-shadow: 0 10px 20px rgba(0,0,0,0.4);
      }
      h1 {
        color: #0FA4AF;
        text-align: center;
        margin-bottom: 20px;
      }
      ul {
        list-style-type: none;
        padding: 0;
      }
      li {
        padding: 10px 0;
        border-bottom: 1px solid #555;
      }
      a {
        color: #fff;
        background-color: #964734;
        padding: 6px 12px;
        border-radius: 6px;
        text-decoration: none;
        margin-left: 10px;
        transition: background-color 0.3s;
      }
      a:hover {
        background-color: #0FA4AF;
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>Student Transactions</h1>
      <ul>
  )rawliteral";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    int index1 = line.indexOf(',');
    int index2 = line.indexOf(',', index1 + 1);
    int index3 = line.indexOf(',', index2 + 1);

    String id = line.substring(0, index1);
    String name = line.substring(index1 + 1, index2);
    String student_class = line.substring(index2 + 1, index3);

    html += "<li><strong>" + name + "</strong> (" + id + ", " + student_class + ")";
    html += " <a href='/view-history?id=" + id + "'>View History</a></li>";
  }
  dataFile.close();

  html += R"rawliteral(
      </ul>
      <br><div style='text-align:center;'><a href='/'>Back to Home</a></div>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

server.on("/view-history", HTTP_GET, [](AsyncWebServerRequest *request){
  if (!request->hasParam("id")) {
    request->send(400, "text/html", "Missing student ID");
    return;
  }

  String id = request->getParam("id")->value();
  String filename = "/transactions_" + id + ".csv";
  File file = SD.open(filename);

  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Transaction History</title>
    <style>
      body {
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        padding: 40px 20px;
        margin: 0;
      }
      .container {
        background: linear-gradient(145deg, #003135, #024950);
        padding: 30px;
        border-radius: 12px;
        max-width: 850px;
        margin: 0 auto;
        box-shadow: 0 10px 20px rgba(0,0,0,0.4);
      }
      h1 {
        color: #0FA4AF;
        text-align: center;
        margin-bottom: 20px;
      }
      table {
        width: 100%;
        border-collapse: collapse;
        background-color: #ffffff11;
      }
      th, td {
        border: 1px solid #ccc;
        padding: 12px;
        text-align: center;
      }
      th {
        background-color: #0FA4AF;
        color: #fff;
      }
      tr:nth-child(even) {
        background-color: #ffffff08;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 8px 14px;
        border-radius: 6px;
        display: inline-block;
        margin-top: 20px;
        transition: background-color 0.3s;
      }
      a:hover {
        background-color: #0FA4AF;
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>Transaction History</h1>
      <table>
        <tr><th>Food</th><th>Price (RM)</th><th>Date & Time</th></tr>
  )rawliteral";

  if (file) {
    while (file.available()) {
      String line = file.readStringUntil('\n');
      int idx1 = line.indexOf(',');
      int idx2 = line.indexOf(',', idx1 + 1);
      String food = line.substring(0, idx1);
      String price = line.substring(idx1 + 1, idx2);
      String timestamp = line.substring(idx2 + 1);
      html += "<tr><td>" + food + "</td><td>" + price + "</td><td>" + timestamp + "</td></tr>";
    }
    file.close();
  } else {
    html += "<tr><td colspan='3'>No transactions found.</td></tr>";
  }

  html += R"rawliteral(
      </table>
      <div style='text-align:center;'><a href='/transactions'>Back</a></div>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});




server.on("/food-list", HTTP_GET, [](AsyncWebServerRequest *request){
  File dataFile = SD.open("/food.csv");
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Food List</title>
    <style>
      body {
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        margin: 0;
        padding: 40px 20px;
      }
      .container {
        background: linear-gradient(145deg, #003135, #024950);
        padding: 30px;
        border-radius: 12px;
        max-width: 1000px;
        margin: 0 auto;
        box-shadow: 0 10px 20px rgba(0,0,0,0.4);
      }
      h1 {
        text-align: center;
        color: #0FA4AF;
        margin-bottom: 25px;
      }
      table {
        width: 100%;
        border-collapse: collapse;
        background-color: #ffffff10;
        color: #F9F9F9;
      }
      th, td {
        padding: 12px;
        border: 1px solid #888;
        text-align: center;
      }
      th {
        background-color: #0FA4AF;
        color: #fff;
      }
      tr:nth-child(even) {
        background-color: #ffffff08;
      }
      img {
        width: 100px;
        height: 100px;
        object-fit: cover;
        border-radius: 6px;
      }
      a {
        text-decoration: none;
        background-color: #964734;
        color: #fff;
        padding: 6px 12px;
        border-radius: 6px;
        transition: background-color 0.3s;
      }
      a:hover {
        background-color: #0FA4AF;
      }
      .back-link {
        display: block;
        text-align: center;
        margin-top: 20px;
      }
    </style>
  </head>
  <body>
    <div class='container'>
      <h1>🍔 Food List</h1>
      <table>
        <tr>
          <th>Food Name</th>
          <th>Price (RM)</th>
          <th>Image Name</th>
          <th>Preview</th>
          <th>Action</th>
        </tr>
  )rawliteral";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    int index1 = line.indexOf(',');
    int index2 = line.indexOf(',', index1 + 1);

    String name = line.substring(0, index1);
    String price = line.substring(index1 + 1, index2);
    String image = line.substring(index2 + 1);
    image.trim();

    html += "<tr>";
    html += "<td>" + name + "</td>";
    html += "<td>RM" + price + "</td>";
    html += "<td>" + image + "</td>";
    html += "<td><img src='/food-image?name=" + image + "' alt='" + name + "'></td>";
    html += "<td><a href='/delete-food?name=" + name + "' onclick='return confirm(\"Delete this item?\")'>Delete</a></td>";
    html += "</tr>";
  }

  dataFile.close();

  html += R"rawliteral(
      </table>
      <a class='back-link' href='/'>⟵ Back to Home</a>
    </div>
  </body>
  </html>
  )rawliteral";

  request->send(200, "text/html", html);
});

server.on("/delete-food", HTTP_GET, [](AsyncWebServerRequest *request){
  if (!request->hasParam("name")) {
    request->send(400, "text/plain", "Missing food name");
    return;
  }

  String targetName = request->getParam("name")->value();
  File dataFile = SD.open("/food.csv", FILE_READ);
  String newContent = "";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    if (!line.startsWith(targetName + ",")) {
      newContent += line + "\n";
    }
  }
  dataFile.close();

  File writeFile = SD.open("/food.csv", FILE_WRITE);
  writeFile.print(newContent);
  writeFile.close();

    String html = R"rawliteral(
  <!DOCTYPE html>
  <html lang='en'>
  <head>
    <meta charset='UTF-8'>
    <title>Food Deleted</title>
    <style>
      body {
        font-family: 'Segoe UI', sans-serif;
        background-color: #1A1A2E;
        color: #F9F9F9;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .container {
        background: linear-gradient(145deg, #003135, #024950);
        padding: 30px 50px;
        border-radius: 15px;
        text-align: center;
        box-shadow: 0 10px 20px rgba(0,0,0,0.4);
      }
      h1 {
        color: #0FA4AF;
        margin-bottom: 20px;
      }
      a {
        text-decoration: none;
        color: #fff;
        background-color: #964734;
        padding: 10px 20px;
        border-radius: 6px;
        transition: background-color 0.3s;
        display: inline-block;
      }
      a:hover {
        background-color: #0FA4AF;
      }
    </style>
  </head>
  <body>
    <div class="container">
      <h1>🍽️ Food Deleted</h1>
      <a href='/food-list'>⟵ Back to Food List</a>
    </div>
  </body>
  </html>
  )rawliteral";
 blink(GREEN_LED);
  request->send(200, "text/html", html);
});

server.on("/clear-cart", HTTP_POST, [](AsyncWebServerRequest *request){
  cartItems.clear();  // Clear the vector holding cart items
  String html = generateCartHTML();  // Re-render updated cart
  request->send(200, "text/html", html);
});


  server.begin();
}

void initNTP() {
  configTime(3600 * 8, 0, "pool.ntp.org", "time.nist.gov");  // GMT+8 for Malaysia
  Serial.print("Waiting for NTP time sync");
  while (time(nullptr) < 100000) {
    Serial.print(".");
    delay(500);
  }
  Serial.println("\nNTP time synchronized!");
}

void loop() {
}
