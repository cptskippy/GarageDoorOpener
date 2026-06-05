
/*
 * HomeSpan Single Garage Door Controller
 * 
 * This sketch implements a Single garage door controller for Apple HomeKit using HomeSpan.
 * Features:
 * - Control a single garage door via HomeKit
 * - Door has a closed sensor and trigger output
 * - Bidirectional status reporting
 * 
 * Hardware Requirements:
 * - ESP32 S3 board (variants like the ESP32 or C3 may struggle to run HomeSpan)
 * - Door closed sensor (reed switches, contact sensors, etc.)
 * - Relay output or trigger pin for door operators
 */
#include "HomeSpan.h"
// ============================================
// PIN DEFINITIONS
// ============================================
// Status and Control Pins
#define STATUS_PIXEL 48
#define STATUS_LED 48
#define CONTROL_PIN 13

// Door 1 pins
#define DOOR1_SENSOR_PIN    7    // Input: Door 1 closed sensor (LOW=closed, HIGH=open)
#define DOOR1_TRIGGER_PIN   9    // Output: Door 1 relay/trigger

// ============================================
// CONFIGURATION CONSTANTS
// ============================================

#define TRIGGER_PULSE_MS    1000  // Duration to pulse the trigger relay (milliseconds)
#define SENSOR_CLOSED_STATE LOW   // Sensor reading when door is closed (LOW or HIGH)
#define BUTTON_PRESSED      HIGH   // Button reading when pressed (adjust based on pull-up/down)

// ============================================
// GARAGE DOOR SERVICE CLASS
// ============================================

struct DEV_GarageDoor : Service::GarageDoorOpener {
  
  SpanCharacteristic *currentDoorState;
  SpanCharacteristic *targetDoorState;
  SpanCharacteristic *obstructionDetected;
  
  int sensorPin;                    // Pin for door closed sensor
  int triggerPin;                   // Pin for door trigger/relay
  
  unsigned long triggerStartTime;   // Time when trigger pulse started
  bool triggerActive;               // Flag indicating trigger is currently pulsed
  int lastSensorState;              // Last known sensor state
  const char* doorName;             // Name for logging
  
  // Constructor
  DEV_GarageDoor(const char* name, int sensor, int trigger) 
    : Service::GarageDoorOpener() {
    
    doorName = name;
    sensorPin = sensor;
    triggerPin = trigger;
    triggerActive = false;
    triggerStartTime = 0;
    
    // Configure hardware pins
    pinMode(sensorPin, INPUT_PULLUP);   // Sensor input with pull-up
    pinMode(triggerPin, OUTPUT);
    digitalWrite(triggerPin, LOW);      // Ensure trigger starts LOW
    
    // Read initial sensor state
    lastSensorState = digitalRead(sensorPin);
    int initialState = (lastSensorState == SENSOR_CLOSED_STATE) ? 1 : 0;  // 1=CLOSED, 0=OPEN
    
    // Create HomeKit characteristics
    currentDoorState = new Characteristic::CurrentDoorState(initialState);
    targetDoorState = new Characteristic::TargetDoorState(initialState);
    obstructionDetected = new Characteristic::ObstructionDetected(false);
        
    Serial.printf("Initialized %s: Sensor=%d, Trigger=%d, Initial State=%s\n", 
                  doorName, sensorPin, triggerPin, initialState ? "CLOSED" : "OPEN");
  }
  
  // HomeKit update method - called when user sends command from HomeKit
  boolean update() {
    int targetState = targetDoorState->getNewVal();
    int currentState = currentDoorState->getVal();
    
    Serial.printf("%s: HomeKit command received - Target=%s, Current=%s\n",
                  doorName,
                  targetState ? "CLOSE" : "OPEN",
                  currentState ? "CLOSED" : "OPEN");
    
    // If target state is different from current state, trigger the door
    if (targetState != currentState) {
      triggerDoor();
      
      // Since we don't know intermediate states, we'll let the sensor update the state
      // For HomeKit responsiveness, we can optimistically set to OPENING/CLOSING
      if (targetState == 0) {  // OPEN
        currentDoorState->setVal(2);  // 2 = OPENING
      } else {  // CLOSE
        currentDoorState->setVal(3);  // 3 = CLOSING
      }
    }
    
    return true;  // Return true to indicate successful update
  }
  
  // Main loop method - called repeatedly to monitor sensors and buttons
  void loop() {
    
    // ========== HANDLE TRIGGER PULSE TIMEOUT ==========
    if (triggerActive && (millis() - triggerStartTime >= TRIGGER_PULSE_MS)) {
      digitalWrite(triggerPin, LOW);
      triggerActive = false;
      Serial.printf("%s: Trigger pulse completed\n", doorName);

      int currentSensorState = digitalRead(sensorPin);
            
      // Determine door state based on sensor
      int newDoorState = (currentSensorState == SENSOR_CLOSED_STATE) ? 1 : 0;  // 1=CLOSED, 0=OPEN
      
      // Update HomeKit if state changed
      if (currentDoorState->getVal() != newDoorState) {
        currentDoorState->setVal(newDoorState);
        targetDoorState->setVal(newDoorState);  // Keep target in sync
        
        Serial.printf("%s: Updating HomeKit - Door is now %s\n",
                      doorName,
                      newDoorState ? "CLOSED" : "OPEN");
      }

    }
    
    // ========== MONITOR DOOR SENSOR ==========
    int currentSensorState = digitalRead(sensorPin);
    
    if (currentSensorState != lastSensorState) {
      lastSensorState = currentSensorState;
      
      // Determine door state based on sensor
      int newDoorState = (currentSensorState == SENSOR_CLOSED_STATE) ? 1 : 0;  // 1=CLOSED, 0=OPEN
      
      // Update HomeKit if state changed
      if (currentDoorState->getVal() != newDoorState) {
        currentDoorState->setVal(newDoorState);
        targetDoorState->setVal(newDoorState);  // Keep target in sync
        
        Serial.printf("%s: Sensor state changed - Door is now %s\n",
                      doorName,
                      newDoorState ? "CLOSED" : "OPEN");
      }
    }
  }
    
  // Trigger the door opener relay/output
  void triggerDoor() {
    if (!triggerActive) {  // Prevent retriggering if already active
      digitalWrite(triggerPin, HIGH);
      triggerActive = true;
      triggerStartTime = millis();
      Serial.printf("%s: Trigger activated for %dms\n", doorName, TRIGGER_PULSE_MS);
    } else {
      Serial.printf("%s: Trigger already active, ignoring command\n", doorName);
    }
  }
};

// ============================================
// IDENTIFY ROUTINE
// ============================================

struct DEV_Identify : Service::AccessoryInformation {
  
  int ledPin;
  
  DEV_Identify(const char* name, const char* manufacturer, const char* model) 
    : Service::AccessoryInformation() {
    
    new Characteristic::Name(name);
    new Characteristic::Manufacturer(manufacturer);
    new Characteristic::SerialNumber("001");
    new Characteristic::Model(model);
    new Characteristic::FirmwareRevision("0.1");
    new Characteristic::Identify();
    
    ledPin = LED_BUILTIN;
    pinMode(ledPin, OUTPUT);
  }
  
  boolean update() {
    // Blink LED when user taps "Identify" in HomeKit
    Serial.println("Identify routine triggered");
    for (int i = 0; i < 6; i++) {
      digitalWrite(ledPin, HIGH);
      delay(200);
      digitalWrite(ledPin, LOW);
      delay(200);
    }
    return true;
  }
};

// ============================================
// ARDUINO SETUP
// ============================================

void setup() {
  
  // Initialize serial communication
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n\n======================================");
  Serial.println("HomeSpan Single Garage Door Controller");
  Serial.println("======================================\n");

  // Set Wifi to automatically start the AP if not configured.
  homeSpan.enableAutoStartAP();
  homeSpan.setApSSID("SingleGarageDoorOpenerSetup");
  homeSpan.setApPassword("12345678");
  
  // Initialize HomeSpan
  homeSpan.begin(Category::GarageDoorOpeners, "Single Garage Door Opener");
  
  // Set HomeSpan configuration
  homeSpan.setControlPin(CONTROL_PIN); // Use GPIO 0 for control button (if available)
  homeSpan.setStatusPin(STATUS_LED); // Use built-in LED for status
  //homeSpan.setStatusPixel(STATUS_PIXEL); // Use built-in NEOPIXEL for status
  homeSpan.setLogLevel(1);          // 0=minimal, 1=normal, 2=verbose
  
  // ========== CREATE HOMEKIT ACCESSORY ==========
  
  new SpanAccessory();
    new DEV_Identify("Garage Door", "DIY", "1GD-01");
    
    // Door 1 Service
    new Service::HAPProtocolInformation();
      new Characteristic::Version("1.1.0");
    
    new DEV_GarageDoor(
      "Garage Door",               // Name
      DOOR1_SENSOR_PIN,            // Sensor pin
      DOOR1_TRIGGER_PIN            // Trigger pin
    );
      
  Serial.println("\nHomeSpan setup complete!");
  Serial.println("Waiting for HomeKit pairing...");
  Serial.println("Setup code will be displayed after first boot.\n");
}

// ============================================
// ARDUINO MAIN LOOP
// ============================================

  int lastSensor1State = 0;

void loop() {
  
  // HomeSpan poll - handles all HomeKit communication and calls loop() methods
  homeSpan.poll();
  
  // Additional processing can be added here if needed

  int currentSensor1State = digitalRead(DOOR1_SENSOR_PIN);
    
  if(currentSensor1State != lastSensor1State)
    Serial.printf("Sensor 1: %d\n", currentSensor1State);

  lastSensor1State = currentSensor1State;
}

/*
 * ============================================
 * USAGE INSTRUCTIONS
 * ============================================
 * 
 * 1. Hardware Setup:
 *    - Connect door closed sensor to GPIO 7 (active LOW)
 *    - Connect door trigger relay to GPIO 9
 * 
 * 2. First Boot:
 *    - Upload sketch to ESP32
 *    - Open Serial Monitor at 115200 baud
 *    - Note the HomeKit setup code displayed
 *    - The setup code will also be shown with 'i' command via serial
 * 
 * 3. Pairing with HomeKit:
 *    - Open Home app on iPhone/iPad
 *    - Tap "Add Accessory"
 *    - Select "More options" and choose your garage door controller
 *    - Enter the 8-digit setup code from serial monitor
 *    - Assign to rooms and name doors as desired
 * 
 * 4. Operation:
 *    - Control doors via Home app, Siri, or automations
 *    - Physical buttons will also update HomeKit status
 *    - Door sensors provide real-time status feedback
 * 
 * 5. Troubleshooting:
 *    - Serial monitor provides detailed logging
 *    - Press 'i' in serial monitor for device information
 *    - Press 's' for detailed status
 *    - Press 'H' to unpair and reset HomeKit configuration
 * 
 * ============================================
 * CUSTOMIZATION OPTIONS
 * ============================================
 * 
 * - Adjust TRIGGER_PULSE_MS for your door opener timing
 * - Change SENSOR_CLOSED_STATE if your sensors are active HIGH
 * - Modify pin assignments in the PIN DEFINITIONS section
 * 
 * ============================================
 */
