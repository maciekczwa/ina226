#include <Wire.h>
#include <TFT_eSPI.h> // TFT_eSPI library for TTGO T-Display
#include <INA226.h>   // INA226 library version 0.6.0 by Rob Tillaart
#include <WiFi.h>

// WiFi credentials
const char *ssid = "kwiatuszek";
const char *password = "gownojestsliskie";

// Initialize the TFT display object
TFT_eSPI tft = TFT_eSPI(); // TTGO T-Display configuration in User_Setup.h
TFT_eSprite buffer = TFT_eSprite(&tft);

// Initialize INA226
INA226 INA(0x40); // I2C address 0x40 for INA226

// Graph settings
#define GRAPH_HEIGHT 60
#define GRAPH_WIDTH 240
#define GRAPH_Y (135 - GRAPH_HEIGHT)     // Position the graph at the bottom of the screen
int graphIndex = 0;                      // Graph scroll index
float currentHistory[GRAPH_WIDTH] = {0}; // History of current values for the graph

void updateGraph(float current);

WiFiServer telnetServer(23);
WiFiClient telnetClient;

void setupTelnet()
{
  telnetServer.begin();
  telnetServer.setNoDelay(true);
}

void handleTelnet()
{
  if (telnetServer.hasClient())
  {
    if (!telnetClient || !telnetClient.connected())
    {
      if (telnetClient)
      {
        telnetClient.stop();
      }
      telnetClient = telnetServer.available();
    }
    else
    {
      telnetServer.available().stop();
    }
  }
}

void sendTelnetData(float voltage, float shuntVoltage, float current, float power)
{
  if (telnetClient && telnetClient.connected())
  {
    telnetClient.print(voltage, 4);
    telnetClient.print(",");
    telnetClient.print(shuntVoltage, 4);
    telnetClient.print(",");
    telnetClient.print(current, 4);
    telnetClient.print(",");
    telnetClient.println(power, 4);
  }
}

void connectToWiFi()
{
  Serial.print("Connecting to WiFi...");
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(1000);
    Serial.print(".");
  }

  Serial.println("Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Display WiFi connection status on TFT
  tft.setCursor(0, 10);
  tft.setTextSize(2);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.println("WiFi Connected!");
  tft.setCursor(0, 50);
  tft.setTextSize(2);
  tft.print("IP: ");
  tft.println(WiFi.localIP());
  delay(2000);
}

void setup()
{
  Serial.begin(115200);

  // Initialize TFT display
  tft.init();
  tft.setRotation(1);                     // Landscape mode for TTGO T-Display
  tft.fillScreen(TFT_BLACK);              // Clear the screen
  tft.setTextColor(TFT_WHITE, TFT_BLACK); // White text with black background

  buffer.createSprite(240, 135); // Create a sprite with the same size as the display

  // Initialize INA226
  Wire.begin();
  if (!INA.begin())
  { // Default I2C address for INA226
    Serial.println("INA226 initialization failed!");
    tft.setCursor(10, 10);
    tft.setTextSize(2);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.println("INA226 Error!");
    while (1)
      ;
  }

  // Set the maximum shunt current (for calibration)
  INA.setMaxCurrentShunt(0.5, 0.100, false); // Example: Set to 1 A max with 0.002 ohms shunt resistance
  INA.setAverage(INA226_16_SAMPLES);         // Set the averaging mode to 64 samples
  INA.setModeShuntBusContinuous();           // Set the operating mode to continuous conversion
  INA.setBusVoltageConversionTime(INA226_8300_us);
  INA.setShuntVoltageConversionTime(INA226_8300_us);
  connectToWiFi();
  setupTelnet();
}

void loop()
{
  buffer.fillSprite(TFT_BLACK);
  // Create a buffer for double buffering

  // Read measurements from INA226
  float voltage = INA.getBusVoltage();           // Bus voltage in volts
  float shuntVoltage = INA.getShuntVoltage_mV(); // Shunt voltage in millivolts
  float current = INA.getCurrent_mA();           // Current in milliamps (mA)
  float power = INA.getPower_mW();               // Power in milliwatts (mW)

  // Debugging (optional)
  Serial.print(voltage, 4);
  Serial.print(",");
  Serial.print(shuntVoltage, 4);
  Serial.print(",");
  Serial.print(current, 4);
  Serial.print(",");
  Serial.println(power, 4);
  sendTelnetData(voltage, shuntVoltage, current, power);

  // Update the buffer
  buffer.fillRect(0, 0, 240, GRAPH_Y, TFT_BLACK); // Clear the upper portion of the buffer

  // Display Voltage
  buffer.setCursor(5, 0);
  buffer.setTextSize(1);
  buffer.println("Voltage [V]");
  buffer.setCursor(5, 15);
  buffer.setTextSize(2);
  buffer.printf("%.3f", voltage);

  // Display Current
  buffer.setCursor(150, 0);
  buffer.setTextSize(1);
  buffer.println("Current [mA]");
  buffer.setCursor(150, 15);
  buffer.setTextSize(2);
  buffer.printf("%.3f", current);

  // Display Power
  buffer.setCursor(80, 0);
  buffer.setTextSize(1);
  buffer.println("Power [mW]");
  buffer.setCursor(80, 15);
  buffer.setTextSize(2);
  buffer.printf("%.1f", power);

  // Calculate the average of the last 5 current values
  float sum = 0;
  int count = 0;
  for (int i = graphIndex - 1; count < 10; i--, count++)
  {
    if (i < 0)
      i += GRAPH_WIDTH; // Wrap around the index
    sum += currentHistory[i];
  }
  float averageCurrent = (count > 0) ? sum / count : 0;

  // Display Average Current

  buffer.setTextSize(2);
  buffer.setCursor(5, 45);
  buffer.printf("AVG:");

  buffer.setTextSize(3);
  buffer.setCursor(100, 40);
  buffer.printf("%.3f", averageCurrent);

  buffer.drawLine(0, GRAPH_Y - 1, 240, GRAPH_Y - 1, TFT_WHITE); // Draw a horizontal line

  // Update the graph for current
  updateGraph(current);

  // Push the buffer to the display
  buffer.pushSprite(0, 0);

  handleTelnet();

  delay(200); // Update every 1000 ms
}

void updateGraph(float current)
{
  // Save value to history and increment index
  currentHistory[graphIndex] = current;
  // Map current (up to 10 mA) to graph height

  for (int i = 0; i < GRAPH_WIDTH; i++)
  {
    float value = currentHistory[i];
    int graphValue = map(value, 0, 10, 0, GRAPH_HEIGHT - 1); // Scale for 10 mA max
    graphValue = constrain(graphValue, 0, GRAPH_HEIGHT - 1);
    buffer.drawLine(i, GRAPH_Y + GRAPH_HEIGHT, i, GRAPH_Y + GRAPH_HEIGHT - graphValue, i == graphIndex ? TFT_RED : TFT_GREEN);
  }
  if (++graphIndex >= GRAPH_WIDTH)
  {
    graphIndex = 0;
  }
}
