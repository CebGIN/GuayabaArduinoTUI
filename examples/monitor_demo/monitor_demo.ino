// Sketch minimo para probar el monitor serie de GuayabaArduinoTUI.
// Compilalo y subilo desde la TUI, y despues abri el monitor (tecla m).

void setup() {
    Serial.begin(9600);
    Serial.println("monitor_demo: listo");
}

void loop() {
    Serial.print("millis = ");
    Serial.println(millis());
    delay(1000);
}
