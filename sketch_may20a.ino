/********************************************************
   FINAL VERSION FIXED
   FUZZY MAMDANI + BLYNK + LCD
   MONITORING KUALITAS AIR IKAN NILA
********************************************************/

/**************** BLYNK ****************/
#define BLYNK_TEMPLATE_ID "TMPL65-0WAOnl"
#define BLYNK_TEMPLATE_NAME "MONITORING KULATIAS AIR"
#define BLYNK_AUTH_TOKEN "BnzmamcUJsPnuR84TGVLnO7LLXMg1cVL"

/**************** LIBRARY ****************/
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <math.h>
#include <string.h>

/**************** WIFI ****************/
char ssid[] = "SMARA";
char pass[] = "bbbbbbbb";

/**************** LCD ****************/
LiquidCrystal_I2C lcd(0x27, 16, 2);

/**************** SENSOR ****************/
#define ONE_WIRE_BUS 4
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

/**************** PIN ****************/
#define PH_PIN 34
#define TURBIDITY_PIN 35 
#define RELAY_BUANG 26
#define RELAY_ISI 27
#define LEVEL_AIR 14

/**************** VARIABEL ****************/
float suhu, ph, kekeruhan, z;
char kualitasAir[10];
char statusSuhu[10];
char statusPH[10];
char statusKekeruhan[10]; 

bool tandonPanas = false;
bool tandonDingin = false;
bool tandonNetral = false;
bool tandonBersih = false;

int statusPompaBuang = 0;
int statusPompaIsi = 0;

/**************** FUZZY ****************/
float mu_suhu_rendah, mu_suhu_normal, mu_suhu_tinggi;
float mu_ph_asam, mu_ph_netral, mu_ph_basa;
float mu_keruh_jernih;
float mu_keruh_sedang;
float mu_keruh_keruh;

float rule[27];

/**************** STABIL SENSOR ****************/
float suhuLama = 0;
float phLama = 0;
float keruhLama = 0;

unsigned long waktuStabilMulai = 0;
/**************** LCD MODE ****************/
int modeDisplay = 0;

/**************** RESPONSE TIME ****************/
unsigned long durasiSensor = 0;
unsigned long durasiFuzzy = 0;
unsigned long durasiBlynk = 0;
unsigned long durasiRelay = 0;

/********************************************************
   FUNCTION PROTOTYPE
********************************************************/
void logikaKontrol();
void prosesAirSedang();
void prosesAirBuruk();
void keputusanTandonFuzzy();
void tampilTandonLCD();

/********************************************************
   SETUP
********************************************************/
void setup() {

  Serial.begin(115200);
  Serial.println("SYSTEM START");

  lcd.init();
  lcd.backlight();

  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  sensors.begin();

  pinMode(RELAY_BUANG, OUTPUT);
  pinMode(RELAY_ISI, OUTPUT);
  pinMode(LEVEL_AIR, INPUT_PULLUP);

  digitalWrite(RELAY_BUANG, HIGH);
  digitalWrite(RELAY_ISI, HIGH);

  lcd.clear();
  lcd.print("SYSTEM READY");
  delay(1500);
}

/********************************************************
   LOOP
********************************************************/
void loop() {
  Serial.println("\n===== LOOP RUN =====");
  Blynk.run();
  
/******** SENSOR ********/
unsigned long tSensor = millis();

bacaSensor();

durasiSensor = millis() - tSensor;

// TENTUKAN STATUS SUHU, pH, DAN KEKERUHAN
updateStatusParameter();

/******** BLYNK ********/
unsigned long tBlynk = millis();

kirimBlynk(); 

durasiBlynk = millis() - tBlynk;

  if (!sensorStabil()) {
    modeDisplay = 0;
    tampilLCD();
    delay(300);
    return;
  }

  /******** FUZZY PROCESS ********/
unsigned long tFuzzy = millis();

fuzzifikasi();
inferensi();
defuzzifikasi();

keputusanTandonFuzzy();

durasiFuzzy = millis() - tFuzzy;

  /******** SERIAL FUZZY ********/
Serial.println("\n===== RESPONSE TIME =====");

Serial.print("Sensor      : ");
Serial.print(durasiSensor);
Serial.println(" ms");

Serial.print("Fuzzy       : ");
Serial.print(durasiFuzzy);
Serial.println(" ms");

Serial.print("Kirim Blynk : ");
Serial.print(durasiBlynk);
Serial.println(" ms");

Serial.println("\n=======================================");
Serial.println("1. FUZZIFIKASI"); 
Serial.println("=======================================");

  Serial.print("μ Suhu Rendah : "); Serial.println(mu_suhu_rendah, 3);
  Serial.print("μ Suhu Normal : "); Serial.println(mu_suhu_normal, 3);
  Serial.print("μ Suhu Tinggi : "); Serial.println(mu_suhu_tinggi, 3);

  Serial.print("μ pH Asam     : "); Serial.println(mu_ph_asam, 3);
  Serial.print("μ pH Netral   : "); Serial.println(mu_ph_netral, 3);
  Serial.print("μ pH Basa     : "); Serial.println(mu_ph_basa, 3);
Serial.print("μ Keruh Jernih : ");
Serial.println(mu_keruh_jernih, 3);

Serial.print("μ Keruh Sedang : ");
Serial.println(mu_keruh_sedang, 3);

Serial.print("μ Keruh Keruh  : ");
Serial.println(mu_keruh_keruh, 3);

  Serial.println("\n2. INFERENSI");
  for (int i = 0; i < 27; i++) {
    Serial.print("Rule "); Serial.print(i + 1);
    Serial.print(" = ");
    Serial.println(rule[i], 3);
  }

  Serial.println("\n3. DEFUZZIFIKASI");
  Serial.print("Z = "); Serial.println(z);
  Serial.print("Kualitas = "); Serial.println(kualitasAir);

  /******** LOGIKA KONTROL ********/
  logikaKontrol();

  tampilLCD();
  kirimBlynk();

  Serial.println("\n===== END CYCLE =====\n");

  delay(2000);
}

/********************************************************
   LOGIKA KONTROL
********************************************************/
void logikaKontrol() {

  // ===============================
  // RESET STATUS TANDON
  // ===============================
  tandonPanas = false;
  tandonDingin = false;
  tandonNetral = false;
  tandonBersih = false;


  // ===============================
  // KUALITAS AIR BAIK
  // ===============================
  if (strcmp(kualitasAir, "BAIK") == 0) {

    Serial.println("STATUS : BAIK");
    Serial.println("Semua aktuator OFF");

    digitalWrite(RELAY_BUANG, HIGH);
    digitalWrite(RELAY_ISI, HIGH);

    statusPompaBuang = 0;
    statusPompaIsi = 0;
  }
  // ===============================
  // KUALITAS AIR SEDANG
  // ===============================
  else if (strcmp(kualitasAir, "SEDANG") == 0) {

    Serial.println("STATUS : SEDANG");

    prosesAirSedang();

  }

  // ===============================
  // KUALITAS AIR BURUK
  // ===============================
  else if (strcmp(kualitasAir, "BURUK") == 0) {

    Serial.println("STATUS : BURUK");

    prosesAirBuruk();

  }

}

/********************************************************
   SENSOR
********************************************************/
void bacaSensor() {

  sensors.requestTemperatures();
  suhu = sensors.getTempCByIndex(0);

  long total = 0;
  for (int i = 0; i < 10; i++) {
    total += analogRead(PH_PIN);
    delay(5);
  }

  float adc = total / 10.0;
  float voltage = adc * (3.3 / 4095.0);

  float v_4 = 1.545;
  float v_7 = 1.101;
  float v_10 = 0.671;

  if (voltage >= v_7) {
    float slope = (v_4 - v_7) / (4.01 - 7.0);
    ph = 7.0 + ((voltage - v_7) / slope);
  } else {
    float slope = (v_10 - v_7) / (10.01 - 7.0);
    ph = 7.0 + ((voltage - v_7) / slope);
  }

  if (ph < 0) ph = 0;
  if (ph > 14) ph = 14;

  Serial.println("===== SENSOR =====");
  Serial.print("Suhu : "); Serial.println(suhu);
  Serial.print("pH : "); Serial.println(ph);
// =============================
// SENSOR KEKERUHAN
// =============================
int adcTurbidity = analogRead(TURBIDITY_PIN);

// Kalibrasi ADC → NTU
kekeruhan = map(adcTurbidity, 2032, 800, 0, 100);

// Batasi hasil
if (kekeruhan < 0) kekeruhan = 0;
if (kekeruhan > 100) kekeruhan = 100;

Serial.print("ADC Turbidity : ");
Serial.println(adcTurbidity);

Serial.print("Kekeruhan (NTU): ");
Serial.println(kekeruhan);
}

/********************************************************
   SENSOR STABIL (FIX)
********************************************************/
bool sensorStabil() {

  static int counter = 0;

  bool stabil =
    abs(suhu - suhuLama) < 0.7 &&
    abs(ph - phLama) < 0.5 &&
    abs(kekeruhan - keruhLama) < 5;

  suhuLama = suhu;
  phLama = ph;
  keruhLama = kekeruhan;

  if (stabil) {
    counter++;
  } else {
    counter = 0;
  }

  return (counter >= 5); // cukup 5 kali stabil
}

/********************************************************
   FUZZY
********************************************************/
void fuzzifikasi() {

  if (suhu <= 26) mu_suhu_rendah = 1;
  else if (suhu < 28) mu_suhu_rendah = (28 - suhu) / 2;
  else mu_suhu_rendah = 0;

  if (suhu <= 26 || suhu >= 32) mu_suhu_normal = 0;
  else if (suhu < 28) mu_suhu_normal = (suhu - 26) / 2;
  else if (suhu <= 30) mu_suhu_normal = 1;
  else mu_suhu_normal = (32 - suhu) / 2;

  if (suhu <= 30) mu_suhu_tinggi = 0;
  else if (suhu < 32) mu_suhu_tinggi = (suhu - 30) / 2;
  else mu_suhu_tinggi = 1;

  if (ph <= 6.5) mu_ph_asam = 1;
  else if (ph < 7.0) mu_ph_asam = (7.0 - ph) / 0.5;
  else mu_ph_asam = 0;

  if (ph <= 6.5 || ph >= 8.0) mu_ph_netral = 0;
  else if (ph < 7.0) mu_ph_netral = (ph - 6.5) / 0.5;
  else if (ph <= 7.5) mu_ph_netral = 1;
  else mu_ph_netral = (8.0 - ph) / 0.5;

  if (ph > 7.5 && ph < 8.0) mu_ph_basa = (ph - 7.5) / 0.5;
  else if (ph >= 8.0) mu_ph_basa = 1;
  else mu_ph_basa = 0;
//=========================
// FUZZY KEKERUHAN
//=========================

// Jernih (0-15 NTU)
if (kekeruhan <= 15)
    mu_keruh_jernih = 1;
else if (kekeruhan < 30)
    mu_keruh_jernih = (30 - kekeruhan) / 15.0;
else
    mu_keruh_jernih = 0;

// Sedang (15-30-50 NTU)
if (kekeruhan <= 15 || kekeruhan >= 50)
    mu_keruh_sedang = 0;
else if (kekeruhan < 30)
    mu_keruh_sedang = (kekeruhan - 15) / 15.0;
else if (kekeruhan <= 40)
    mu_keruh_sedang = 1;
else
    mu_keruh_sedang = (50 - kekeruhan) / 10.0;

// Keruh (>50 NTU)
if (kekeruhan <= 40)
    mu_keruh_keruh = 0;
else if (kekeruhan < 50)
    mu_keruh_keruh = (kekeruhan - 40) / 10.0;
else
    mu_keruh_keruh = 1;

}
/********************************************************
   INFERENSI
********************************************************/
void inferensi() {

rule[0]  = min(min(mu_suhu_rendah ,mu_ph_asam   ),mu_keruh_keruh);
rule[1]  = min(min(mu_suhu_rendah ,mu_ph_asam   ),mu_keruh_sedang);
rule[2]  = min(min(mu_suhu_rendah ,mu_ph_asam   ),mu_keruh_jernih);

rule[3]  = min(min(mu_suhu_rendah ,mu_ph_netral),mu_keruh_keruh);
rule[4]  = min(min(mu_suhu_rendah ,mu_ph_netral),mu_keruh_sedang);
rule[5]  = min(min(mu_suhu_rendah ,mu_ph_netral),mu_keruh_jernih);

rule[6]  = min(min(mu_suhu_rendah ,mu_ph_basa),mu_keruh_keruh);
rule[7]  = min(min(mu_suhu_rendah ,mu_ph_basa),mu_keruh_sedang);
rule[8]  = min(min(mu_suhu_rendah ,mu_ph_basa),mu_keruh_jernih);

rule[9]  = min(min(mu_suhu_normal ,mu_ph_asam),mu_keruh_keruh);
rule[10] = min(min(mu_suhu_normal ,mu_ph_asam),mu_keruh_sedang);
rule[11] = min(min(mu_suhu_normal ,mu_ph_asam),mu_keruh_jernih);

rule[12] = min(min(mu_suhu_normal ,mu_ph_netral),mu_keruh_keruh);
rule[13] = min(min(mu_suhu_normal ,mu_ph_netral),mu_keruh_sedang);
rule[14] = min(min(mu_suhu_normal ,mu_ph_netral),mu_keruh_jernih);

rule[15] = min(min(mu_suhu_normal ,mu_ph_basa),mu_keruh_keruh);
rule[16] = min(min(mu_suhu_normal ,mu_ph_basa),mu_keruh_sedang);
rule[17] = min(min(mu_suhu_normal ,mu_ph_basa),mu_keruh_jernih);

rule[18] = min(min(mu_suhu_tinggi ,mu_ph_asam),mu_keruh_keruh);
rule[19] = min(min(mu_suhu_tinggi ,mu_ph_asam),mu_keruh_sedang);
rule[20] = min(min(mu_suhu_tinggi ,mu_ph_asam),mu_keruh_jernih);

rule[21] = min(min(mu_suhu_tinggi ,mu_ph_netral),mu_keruh_keruh);
rule[22] = min(min(mu_suhu_tinggi ,mu_ph_netral),mu_keruh_sedang);
rule[23] = min(min(mu_suhu_tinggi ,mu_ph_netral),mu_keruh_jernih);

rule[24] = min(min(mu_suhu_tinggi ,mu_ph_basa),mu_keruh_keruh);
rule[25] = min(min(mu_suhu_tinggi ,mu_ph_basa),mu_keruh_sedang);
rule[26] = min(min(mu_suhu_tinggi ,mu_ph_basa),mu_keruh_jernih);

}

void defuzzifikasi() {

  // ===========================
  // AGREGASI RULE BURUK
  // ===========================
  float buruk = max(
      max(max(rule[0], rule[1]), max(rule[2], rule[3])),
      max(
          max(rule[6], rule[7]),
          max(
              max(rule[8], rule[9]),
              max(
                  max(rule[15], rule[18]),
                  max(
                      max(rule[19], rule[20]),
                      max(
                          max(rule[21], rule[24]),
                          max(rule[25], rule[26])
                      )
                  )
              )
          )
      )
  );

  // ===========================
  // AGREGASI RULE SEDANG
  // ===========================
  float sedang = max(
      max(max(rule[4], rule[5]), max(rule[10], rule[11])),
      max(
          max(rule[12], rule[16]),
          max(
              max(rule[17], rule[22]),
              rule[23]
          )
      )
  );

  // ===========================
  // AGREGASI RULE BAIK
  // ===========================
  float baik = max(rule[13], rule[14]);

  // ===========================
  // DEFUZZIFIKASI
  // ===========================
  float zNum =
      (buruk * 25) +
      (sedang * 60) +
      (baik * 90);

  float zDen =
      buruk +
      sedang +
      baik;

  if (zDen == 0)
      z = 0;
  else
      z = zNum / zDen;

  // ===========================
  // HASIL
  // ===========================
  if (z >= 70)
      strcpy(kualitasAir, "BAIK");
  else if (z >= 40)
      strcpy(kualitasAir, "SEDANG");
  else
      strcpy(kualitasAir, "BURUK");
}

/********************************************************
   LCD
********************************************************/
void tampilLCD() {

  static bool halaman = false;

  lcd.clear();

  if (!halaman) {

    lcd.setCursor(0,0);
    lcd.print("T:");
    lcd.print(suhu,1);

    lcd.print(" pH:");
    lcd.print(ph,1);

    lcd.setCursor(0,1);
    lcd.print(kualitasAir);
    lcd.print(" Z:");
    lcd.print(z,0);

  }
  else {

    lcd.setCursor(0,0);
    lcd.print("Kekeruhan");

    lcd.setCursor(0,1);
    lcd.print(kekeruhan);
    lcd.print(" ADC");

  }

  halaman = !halaman;

}

void updateStatusParameter() {

  // STATUS SUHU
  if (suhu <= 26) {
    strcpy(statusSuhu, "DINGIN");
  }
  else if (suhu >= 32) {
    strcpy(statusSuhu, "PANAS");
  }
  else {
    strcpy(statusSuhu, "NORMAL");
  }

  // STATUS pH
  if (ph <= 6.5) {
    strcpy(statusPH, "ASAM");
  }
  else if (ph >= 8.0) {
    strcpy(statusPH, "BASA");
  }
  else {
    strcpy(statusPH, "NETRAL");
  }

  // STATUS KEKERUHAN
  if (kekeruhan <= 15) {
    strcpy(statusKekeruhan, "JERNIH");
  }
  else if (kekeruhan <= 50) {
    strcpy(statusKekeruhan, "SEDANG");
  }
  else {
    strcpy(statusKekeruhan, "KERUH");
  }
}

/********************************************************
   BLYNK
********************************************************/
void kirimBlynk() {

  Blynk.virtualWrite(V0, suhu);
  Blynk.virtualWrite(V1, ph);
  Blynk.virtualWrite(V2, kualitasAir);
  Blynk.virtualWrite(V3, z);
  Blynk.virtualWrite(V4, statusPompaBuang);
  Blynk.virtualWrite(V5, statusPompaIsi);
  Blynk.virtualWrite(V6, kekeruhan);
  Blynk.virtualWrite(V7, tandonPanas);
  Blynk.virtualWrite(V8, tandonDingin);
  Blynk.virtualWrite(V9, tandonNetral);
  Blynk.virtualWrite(V10, tandonBersih);
  Blynk.virtualWrite(V11, statusSuhu);
  Blynk.virtualWrite(V12, statusPH);
  Blynk.virtualWrite(V13, statusKekeruhan);
}

/********************************************************
   KEPUTUSAN TANDON BERDASARKAN FUZZY
********************************************************/
void keputusanTandonFuzzy(){

  // Reset semua tandon
  tandonPanas = false;
  tandonDingin = false;
  tandonNetral = false;
  tandonBersih = false;


  // Suhu rendah
  if(mu_suhu_rendah > 0.5){
    tandonPanas = true;
  }


  // Suhu tinggi
  if(mu_suhu_tinggi > 0.5){
    tandonDingin = true;
  }


  // pH tidak sesuai
  if(mu_ph_asam > 0.5 || mu_ph_basa > 0.5){
    tandonNetral = true;
  }


  // Air keruh
  if(mu_keruh_keruh > 0.5){
    tandonBersih = true;
  }


  Serial.println("===== KEPUTUSAN TANDON =====");


  if(tandonPanas){
    Serial.println("Tandon Air Panas AKTIF");
  }

  if(tandonDingin){
    Serial.println("Tandon Air Dingin AKTIF");
  }

  if(tandonNetral){
    Serial.println("Tandon Air Netral AKTIF");
  }

  if(tandonBersih){
    Serial.println("Tandon Air Bersih AKTIF");
  }

}

void tampilTandonLCD(){

lcd.clear();

lcd.setCursor(0,0);

if(tandonPanas){
  lcd.print("ISI: PANAS");
}

else if(tandonDingin){
  lcd.print("ISI: DINGIN");
}

else if(tandonNetral){
  lcd.print("ISI: NETRAL");
}

else if(tandonBersih){
  lcd.print("ISI: BERSIH");
}


lcd.setCursor(0,1);

if(tandonBersih && tandonNetral){
  lcd.print("NETRAL+BERSIH");
}

else if(tandonPanas && tandonNetral){
  lcd.print("PANAS+NETRAL");
}

else{
  lcd.print("1 TANDON AKTIF");
}

}

/********************************************************
   POMPA
********************************************************/
void prosesAirBuruk() {

  // =========================
  // 1. SET STATUS DULU
  // =========================
  strcpy(kualitasAir, "BURUK");
  modeDisplay = 1;

  statusPompaBuang = 0;
  statusPompaIsi = 0;

  // UPDATE DISPLAY TERLEBIH DAHULU
  tampilLCD();
  kirimBlynk();

  Serial.println("STATUS: BURUK TERDETEKSI -> MULAI PROSES");

  delay(1000); // kasih waktu LCD & Blynk update

  // Menampilkan tandon yang dipilih
keputusanTandonFuzzy();

delay(1000);

// =========================
// 2. POMPA BUANG AKTIF
// =========================
unsigned long tRelay = millis();

digitalWrite(RELAY_BUANG, LOW);

durasiRelay = millis() - tRelay;

statusPompaBuang = 1;

kirimBlynk();

Serial.println("POMPA BUANG ON");
Serial.print("Respon Relay : ");
Serial.print(durasiRelay);
Serial.println(" ms");

delay(5000);

digitalWrite(RELAY_BUANG, HIGH);
statusPompaBuang = 0;

kirimBlynk();
Serial.println("POMPA BUANG OFF");

// =========================
// 3. POMPA ISI AKTIF
// =========================
modeDisplay = 2;


// TAMPILKAN TANDON YANG DIPILIH FUZZY
tampilTandonLCD();

Serial.println("===== TANDON YANG DIGUNAKAN =====");

if(tandonPanas){
  Serial.println("Tandon Air Panas DIGUNAKAN");
}

if(tandonDingin){
  Serial.println("Tandon Air Dingin DIGUNAKAN");
}

if(tandonNetral){
  Serial.println("Tandon Air Netral DIGUNAKAN");
}

if(tandonBersih){
  Serial.println("Tandon Air Bersih DIGUNAKAN");
}


// POMPA ISI AKTIF
digitalWrite(RELAY_ISI, LOW);
statusPompaIsi = 1;

kirimBlynk();

Serial.println("POMPA ISI ON");

while (digitalRead(LEVEL_AIR) == 1) {

  Blynk.run();
  kirimBlynk();

  Serial.println("PROSES PENGISIAN AIR...");
  Serial.println("LEVEL AIR BELUM PENUH");

  delay(500);
}

Serial.println("LEVEL AIR PENUH");
Serial.println("POMPA ISI OFF");

digitalWrite(RELAY_ISI, HIGH);  // Pompa OFF
statusPompaIsi = 0;             // Status OFF

kirimBlynk();                   // Kirim nilai 0 ke Blynk

Serial.println("POMPA ISI OFF");
// =========================
// 4. JEDA STABIL
// =========================
Serial.println("WAIT 20 DETIK STABILISASI...");

lcd.clear();
lcd.setCursor(0,0);
lcd.print("MENUNGGU");
lcd.setCursor(0,1);
lcd.print("20 DETIK...");

delay(20000);

// =========================
// CEK SENSOR SAMPAI STABIL
// =========================

// Reset pembanding
suhuLama = 0;
phLama = 0;
keruhLama = 0;

while (true) {

  bacaSensor();      // Baca sensor TERLEBIH DAHULU
  Blynk.run();

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("CEK SENSOR");
  lcd.setCursor(0,1);
  lcd.print("STABIL...");

  // Baru cek apakah sudah stabil
  if (sensorStabil()) {
    break;
  }

  delay(500);
}

// =========================
// RESET DISPLAY
// =========================
modeDisplay = 0;
tampilLCD();
}
/********************************************************
   PROSES AIR SEDANG
********************************************************/
void prosesAirSedang() {

  Serial.println("STATUS : SEDANG");
  Serial.println("PERGANTIAN SEBAGIAN AIR");


  // =========================
  // 1. POMPA BUANG AKTIF
  // =========================
  digitalWrite(RELAY_BUANG, LOW);

  statusPompaBuang = 1;
  kirimBlynk();

  Serial.println("POMPA BUANG ON");
  Serial.println("Mengurangi sebagian volume air");

  delay(5000); // waktu pembuangan sebagian air


  digitalWrite(RELAY_BUANG, HIGH);

  statusPompaBuang = 0;
  kirimBlynk();

  Serial.println("POMPA BUANG OFF");


  // =========================
  // 2. TENTUKAN TANDON
  // =========================
  keputusanTandonFuzzy();

  tampilTandonLCD();


  Serial.println("===== TANDON PENGISIAN =====");

  if(tandonPanas){
    Serial.println("Tandon Air Panas DIGUNAKAN");
  }

  if(tandonDingin){
    Serial.println("Tandon Air Dingin DIGUNAKAN");
  }

  if(tandonNetral){
    Serial.println("Tandon Air Netral DIGUNAKAN");
  }

  if(tandonBersih){
    Serial.println("Tandon Air Bersih DIGUNAKAN");
  }


  // =========================
  // 3. POMPA ISI AKTIF
  // =========================
  digitalWrite(RELAY_ISI, LOW);

  statusPompaIsi = 1;
  kirimBlynk();

  Serial.println("POMPA ISI ON");


  while(digitalRead(LEVEL_AIR)==1){

    Blynk.run();
    kirimBlynk();

    Serial.println("PROSES PENGISIAN AIR...");
    Serial.println("LEVEL AIR BELUM PENUH");

    delay(500);
  }


  digitalWrite(RELAY_ISI, HIGH);

  statusPompaIsi = 0;
  kirimBlynk();


  Serial.println("LEVEL AIR PENUH");
  Serial.println("POMPA ISI OFF");

}