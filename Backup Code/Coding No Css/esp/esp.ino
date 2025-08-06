#include <WiFi.h>
#include <time.h>
#include <ESPAsyncWebServer.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define SD_CS_PIN 5  // Chip Select pin for SD card
#define BUTTON_PIN 4  // New button pin for triggering total and payment process

// Create the lcd object with I2C address 0x27 (or 0x3F if 0x27 doesn't work)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// WiFi Credentials
const char* ssid = "Suasana A-16-13_2.4G";
const char* password = "rentdeer@A1613";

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
  String html = "<h2>Cart</h2>";
  float total = 0;
  for (size_t i = 0; i < cartItems.size(); i++) {
    float itemTotal = cartItems[i].quantity * cartItems[i].price;
    total += itemTotal;
    html += "<p>" + cartItems[i].food_name + " x" + String(cartItems[i].quantity) + " = RM" + String(itemTotal, 2);
    html += " <button onclick=\"adjustQuantity('" + cartItems[i].food_name + "', 'minus')\">&minus;</button></p>";
  }

  html += "<h3>Total: RM" + String(total, 2) + "</h3>";
  if (cartItems.size() > 0) {
    html += "<a href='/payment'><button>Proceed to Payment</button></a>";
    html += "<button onclick='clearCart()' class='clear-button'>🗑️ Clear Cart</button><br>";
  }
  html += "<br><a href='/'>Go back to Main Page</a>";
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


void setup() {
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

  // Serve the HTML main page with the IP address and hyperlinks
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = "<html><body>";
    html += "<h1>Welcome to Student Registration</h1>";
    html += "<p>ESP32 IP Address: " + ipAddress + "</p>";
    html += "<p><a href='/register'>Go to Registration Page</a></p>";
    html += "<p><a href='/list'>View Registered Students</a></p>";
    html += "<p><a href='/food-register'>Register Food</a></p>";
    html += "<p><a href='/food-images'>View Food Images</a></p>";
    html += "<p><a href='/buy'>Go to Buy Food</a></p>"; 
    html += "<p><a href='/transactions'>View Transaction History</a></p>";
    html += "<p><a href='/food-list'>View & Delete Food Items</a></p>";
    html += "</body></html>";
    request->send(200, "text/html", html);
  });

  // Serve the registration form
  server.on("/register", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = "<html><body>";
    html += "<h1>Student Registration</h1>";
    html += "<form action='/register' method='POST'>";
    html += "Student ID: <input type='text' id='student_id' name='student_id' value='" + scannedRFID + "' readonly><br>";
    html += "<button type='button' onclick='scanRFID()'>Scan Student Card</button><br>";
    html += "Name: <input type='text' name='name' required><br>";  // Add 'required' here
    html += "Class: <input type='text' name='class' required><br>";  // Add 'required' here
    html += "Emergency Contact: <input type='text' name='emergency_contact' required><br>";  // Add 'required' here
    html += "Nickname: <input type='text' name='nickname' required><br>";  // Add 'required' here
    html += "Balance: <input type='number' name='balance' value='0' required><br>";  // Add 'required' and default balance of 0
    html += "Pin Number: <input type='password' name='pin' required><br>";  // Add pin number
    html += "<input type='submit' value='Register'>";
    html += "</form>";
    html += "<script>";
    html += "function scanRFID() {";
    html += "  fetch('/scan').then(response => response.text()).then(data => {";
    html += "    document.getElementById('student_id').value = data;";  // Set RFID value
    html += "  });";
    html += "}";  // JS function to call the scan function
    html += "</script>";
    html += "</body></html>";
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
      String html = "<html><body>";
      html += "<h1>Error: Student ID already exists!</h1>";
      html += "<p>The Student ID: " + student_id + " is already registered. Please use a different ID.</p>";
      html += "<a href='/register'>Go back to Registration</a>";
      html += "</body></html>";
      request->send(200, "text/html", html);
      return;  // Stop further execution and prevent registration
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
      Serial.println("Student registered and saved to SD card");

      // Response back to user
      String html = "<html><body>";
      html += "<h1>Registration Successful!</h1>";
      html += "<p>Student ID: " + student_id + "</p>";
      html += "<p>Name: " + name + "</p>";
      html += "<p>Class: " + student_class + "</p>";
      html += "<p>Emergency Contact: " + emergency_contact + "</p>";
      html += "<p>Nickname: " + nickname + "</p>";
      html += "<p>Balance: " + balance + "</p>";
      html += "<p>Pin: " + pin + "</p>";  // Show the pin for confirmation (remove in production)
      html += "<a href='/'>Go back to Main Page</a>";
      html += "</body></html>";
      request->send(200, "text/html", html);
    } else {
      Serial.println("Error opening file for writing");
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
    String html = "<html><body><h1>Registered Students</h1>";

    // Create table structure with Edit and Delete buttons
    html += "<table border='1'><tr><th>Student ID</th><th>Name</th><th>Class</th><th>Emergency Contact</th><th>Nickname</th><th>Balance</th><th>Pin</th><th>Actions</th></tr>";
    if (dataFile) {
      while (dataFile.available()) {
        String line = dataFile.readStringUntil('\n');
        // Split the CSV data into columns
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

        // Add a row to the table for each student with Edit/Delete buttons
        html += "<tr><td>" + student_id + "</td><td>" + name + "</td><td>" + student_class + "</td><td>" + emergency_contact + "</td><td>" + nickname + "</td><td>" + balance + "</td><td>" + pin + "</td>";
        html += "<td><a href='/edit?id=" + student_id + "'>Edit</a> | <a href='/delete?id=" + student_id + "'>Delete</a></td></tr>";
      }
      dataFile.close();
    } else {
      html += "<tr><td colspan='7'>No students registered yet.</td></tr>";
    }

    // End the table and provide a link to go back to the main page
    html += "</table><br><a href='/'>Go back to Main Page</a>";
    html += "</body></html>";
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

     // Get the student details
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
    String pin = studentData.substring(index6 + 1);  // Added pin extraction

    String html = "<html><body>";
    html += "<h1>Edit Student</h1>";
    html += "<form action='/update' method='POST'>";
    html += "Student ID: <input type='text' name='student_id' value='" + student_id + "' readonly><br>";
    html += "Name: <input type='text' name='name' value='" + name + "'><br>";
    html += "Class: <input type='text' name='class' value='" + student_class + "'><br>";
    html += "Emergency Contact: <input type='text' name='emergency_contact' value='" + emergency_contact + "'><br>";
    html += "Nickname: <input type='text' name='nickname' value='" + nickname + "'><br>";
    html += "Balance: <input type='number' name='balance' value='" + balance + "'><br>";
    html += "Pin Number: <input type='number' name='pin' value='" + pin + "'><br>";  // Added Pin input field
    html += "<input type='submit' value='Save Changes'>";
    html += "</form>";
    html += "<br><a href='/list'>Go back to Student List</a>";
    html += "</body></html>";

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
    String pin = request->getParam("pin", true)->value();  // Get the Pin value

    // Read the existing file
    File dataFile = SD.open("/students.csv", FILE_READ);
    String allData = "";
    
    while (dataFile.available()) {
      String line = dataFile.readStringUntil('\n');
      if (line.startsWith(student_id)) {
        // Update the student record, including the Pin Number
        line = student_id + "," + name + "," + student_class + "," + emergency_contact + "," + nickname + "," + balance + "," + pin;  // Update line with pin
      }
      allData += line + "\n";
    }
    dataFile.close();

    // Write the updated data back to the file
    File writeFile = SD.open("/students.csv", FILE_WRITE);
    writeFile.print(allData);
    writeFile.close();

    // Send a confirmation message to the user
    String html = "<html><body>";
    html += "<h1>Student Updated Successfully!</h1>";
    html += "<p>Student ID: " + student_id + "</p>";
    html += "<a href='/list'>Go back to Student List</a>";
    html += "</body></html>";

    request->send(200, "text/html", html);
  });

  // Delete student data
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

    // Send a confirmation message to the user
    String html = "<html><body>";
    html += "<h1>Student Deleted Successfully!</h1>";
    html += "<a href='/list'>Go back to Student List</a>";
    html += "</body></html>";

    request->send(200, "text/html", html);
  });




  // Serve the page with the list of available images
  server.on("/food-images", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = "<html><body>";
    html += "<h1>Select a Food Image</h1>";

    // List files in the "Food Picture" folder
    File dir = SD.open("/Food Picture");
    if (dir) {
      while (true) {
        File entry = dir.openNextFile();
        if (!entry) {
          break;  // No more files
        }

        String filename = entry.name();
        if (filename.endsWith(".jpg") || filename.endsWith(".png")) {
          html += "<p><a href='/food-image?name=" + filename + "'>" + filename + "</a></p>";
        }
        entry.close();
      }
      dir.close();
    } else {
      html += "<p>Error accessing Food Picture folder.</p>";
    }

    html += "</body></html>";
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
    String html = "<html><body>";
    html += "<h1>Food Registration</h1>";
    html += "<form action='/food-register' method='POST'>";
    html += "Food Name: <input type='text' name='food_name' required><br>";
    html += "Price: <input type='number' name='price' required><br>";
    html += "Image Name (e.g., roti.jpg): <input type='text' name='image_name' required><br>";
    html += "<input type='submit' value='Register Food'>";
    html += "</form>";
    html += "</body></html>";
    request->send(200, "text/html", html);
  });

  // Handle food registration data submission
  server.on("/food-register", HTTP_POST, [](AsyncWebServerRequest *request){
    String food_name, price, image_name;

    // Get form data
    if (request->hasParam("food_name", true)) {
      food_name = request->getParam("food_name", true)->value();
    }
    if (request->hasParam("price", true)) {
      price = request->getParam("price", true)->value();
    }
    if (request->hasParam("image_name", true)) {
      image_name = request->getParam("image_name", true)->value();
    }

    // Store data in CSV format on SD card
    File dataFile = SD.open("/food.csv", FILE_APPEND);
    if (dataFile) {
      dataFile.print(food_name);
      dataFile.print(",");
      dataFile.print(price);
      dataFile.print(",");
      dataFile.println(image_name);  // Save the image name in CSV
      dataFile.close();
      Serial.println("Food registered and saved to SD card");

      // Response back to user with food details and image
      String html = "<html><body>";
      html += "<h1>Food Registration Successful!</h1>";
      html += "<p>Food Name: " + food_name + "</p>";
      html += "<p>Price: " + price + "</p>";
      html += "<p>Image Name: " + image_name + "</p>";
      html += "<p>Make sure to manually place the image file in the 'Food Picture' folder on the SD card.</p>";

      // Display the actual image from the SD card
      html += "<img src='/food-image?name=" + image_name + "' alt='Food Image' style='width:300px;height:300px;'><br>";
      html += "<a href='/'>Go back to Main Page</a>";
      html += "</body></html>";
      request->send(200, "text/html", html);
    } else {
      Serial.println("Error opening file for writing");
      request->send(500, "text/html", "<html><body><h1>Error saving food data</h1></body></html>");
    }
  });






  // Serve the Buying Page where food is displayed and can be added to the cart
  server.on("/buy", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = "<html><head>";
    // Include CSS for styling the layout
    html += "<style>";
    html += "body { font-family: Arial, sans-serif; }";
    html += ".food-item { display: inline-block; width: 30%; margin: 10px; padding: 10px; border: 1px solid #ccc; border-radius: 8px; text-align: center; background-color: #f9f9f9; }";
    html += ".food-item img { width: 200px; height: 200px; object-fit: cover; margin-bottom: 10px; }";  // Increased image size
    html += ".food-item p { font-size: 16px; }";
    html += ".cart { margin-top: 30px; padding: 10px; background-color: #f1f1f1; border-radius: 8px; border: 1px solid #ccc; }";
    html += ".cart h2 { font-size: 18px; }";
    html += ".cart p { font-size: 16px; }";
    html += ".container { display: grid; grid-template-columns: repeat(3, 1fr); gap: 20px; padding: 20px; }";  // 3-column grid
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
html += "<div class='cart' id='cart'>";
html += generateCartHTML();
html += "</div>";


    // Add AJAX to submit the form without reloading the page
    html += "<script>";
    html += "const forms = document.querySelectorAll('.add-to-cart-form');";
    html += "forms.forEach(form => {";
    html += "  form.addEventListener('submit', function(e) {";
    html += "    e.preventDefault();";  // Prevent form submission
    html += "    const formData = new FormData(form);";
    html += "    fetch('/add-to-cart', {";
    html += "      method: 'POST',";
    html += "      body: formData";
    html += "    })";
    html += "    .then(response => response.text())";
    html += "    .then(data => {";
    html += "      document.getElementById('cart').innerHTML = data;";  // Update cart content
    html += "    });";
    html += "  });";
    html += "});";
    html += "function adjustQuantity(foodName, action) {";
    html += "  fetch('/adjust-quantity', {";
    html += "    method: 'POST',";
    html += "    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },";
    html += "    body: `food_name=${encodeURIComponent(foodName)}&action=${action}`";
    html += "  })";
    html += "  .then(response => response.text())";
    html += "  .then(data => {";
    html += "    document.getElementById('cart').innerHTML = data;";
    html += "  });";
    html += "}";
    html += "function clearCart() {";
html += "  fetch('/clear-cart', { method: 'POST' })";
html += "    .then(response => response.text())";
html += "    .then(data => { document.getElementById('cart').innerHTML = data; });";
html += "}";

    html += "</script>";

    html += "</body></html>";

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
    String html = "<html><body><script>window.location.href='" + redirectUrl + "';</script></body></html>";
    request->send(200, "text/html", html);
  } else {
    request->send(200, "text/html", "<html><body><script>alert('Invalid UID.'); window.location.href='/buy';</script></body></html>");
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
        request->send(200, "text/html", "<html><body><script>alert('Payment failed: Insufficient balance.'); window.location.href='/buy';</script></body></html>");
        return;
      }

String html = "<html><body>";
html += "<h1>Student Info</h1>";
html += "<p><strong>ID:</strong> " + uid + "</p>";
html += "<p><strong>Name:</strong> " + name + "</p>";
html += "<p><strong>Class:</strong> " + student_class + "</p>";
html += "<p><strong>Balance:</strong> RM" + balance + "</p>";
html += "<p><strong>Total Purchase:</strong> RM" + String(lastPurchaseTotal, 2) + "</p>";
html += "<form action='/verify-pin' method='POST'>";
html += "<input type='hidden' name='uid' value='" + uid + "'>";
html += "<input type='password' name='pin' placeholder='Enter PIN' required>";
html += "<input type='submit' value='Confirm Payment'>";
html += "</form>";
html += "<br><a href='/buy'>Cancel</a>";
html += "</body></html>";
request->send(200, "text/html", html);


      // Reset cart after showing info

    } else {
      // UID not found
      String html = "<html><body>";
      html += "<h1>Student Not Found</h1>";
      html += "<p>The scanned ID (" + uid + ") is not registered.</p>";
      html += "<a href='/register'>Go to Registration</a>";
      html += "</body></html>";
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
          String html = "<html><body><h1>Payment Failed</h1>";
          html += "<p>Insufficient balance for this purchase.</p>";
          html += "<a href='/buy'>Go Back to Buy Page</a></body></html>";
          request->send(200, "text/html", html);
          dataFile.close();
          return;
        }
      } else {
        // Incorrect PIN
        String html = "<html><body><h1>Invalid PIN</h1>";
        html += "<p>The PIN entered does not match our records.</p>";
        html += "<a href='/buy'>Go Back to Buy Page</a></body></html>";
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

String html = "<html><body><h1>Payment Successful</h1>";
html += "<p><strong>Name:</strong> " + name + "</p>";
html += "<p><strong>Class:</strong> " + student_class + "</p>";
html += "<p><strong>Previous Balance:</strong> RM" + String(balance, 2) + "</p>";
html += "<p><strong>Total Purchase:</strong> RM" + String(lastPurchaseTotal, 2) + "</p>";
html += "<p><strong>New Balance:</strong> RM" + String(newBalance, 2) + "</p>";
html += "<a href='/'>Back to Home</a></body></html>";

    request->send(200, "text/html", html);
  } else {
    request->send(500, "text/html", "<html><body><h1>Unexpected Error</h1></body></html>");
  }
});





server.on("/transactions", HTTP_GET, [](AsyncWebServerRequest *request){
  File dataFile = SD.open("/students.csv");
  String html = "<html><body><h1>Student Transactions</h1><ul>";

  while (dataFile.available()) {
    String line = dataFile.readStringUntil('\n');
    int index1 = line.indexOf(',');
    int index2 = line.indexOf(',', index1 + 1);
    int index3 = line.indexOf(',', index2 + 1);

    String id = line.substring(0, index1);
    String name = line.substring(index1 + 1, index2);
    String student_class = line.substring(index2 + 1, index3);

    html += "<li><b>" + name + "</b> (" + id + ", " + student_class + ") ";
    html += "<a href='/view-history?id=" + id + "'>View Transaction History</a></li>";
  }
  dataFile.close();
  html += "</ul><br><a href='/'>Go back</a></body></html>";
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

  String html = "<html><body><h1>Transaction History</h1>";
  html += "<table border='1'><tr><th>Food</th><th>Price</th><th>Date & Time</th></tr>";

  if (file) {
    while (file.available()) {
      String line = file.readStringUntil('\n');
      int idx1 = line.indexOf(',');
      int idx2 = line.indexOf(',', idx1 + 1);
      String food = line.substring(0, idx1);
      String price = line.substring(idx1 + 1, idx2);
      String timestamp = line.substring(idx2 + 1);
      html += "<tr><td>" + food + "</td><td>RM" + price + "</td><td>" + timestamp + "</td></tr>";
    }
    file.close();
  } else {
    html += "<tr><td colspan='3'>No transactions found.</td></tr>";
  }

  html += "</table><br><a href='/transactions'>Back</a></body></html>";
  request->send(200, "text/html", html);
});




server.on("/food-list", HTTP_GET, [](AsyncWebServerRequest *request){
  File dataFile = SD.open("/food.csv");
  String html = "<html><body><h1>Food List</h1>";
  html += "<table border='1'><tr><th>Food Name</th><th>Price</th><th>Image Name</th><th>Image</th><th>Action</th></tr>";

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

    // 🖼 Show image preview using the image serving route
    html += "<td><img src='/food-image?name=" + image + "' style='width:100px;height:100px'></td>";

    html += "<td><a href='/delete-food?name=" + name + "' onclick='return confirm(\"Delete this item?\")'>Delete</a></td>";
    html += "</tr>";
  }

  dataFile.close();
  html += "</table><br><a href='/'>Back to Home</a></body></html>";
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

  request->send(200, "text/html", "<html><body><h1>Food Deleted</h1><a href='/food-list'>Back to Food List</a></body></html>");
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
