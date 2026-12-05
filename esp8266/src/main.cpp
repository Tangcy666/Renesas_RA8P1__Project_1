#include "EMQX/EMQX_MQTT.h"

#define DATA_BUFFER_SIZE 4200
char Uart_DataBuffer[DATA_BUFFER_SIZE] = {0};
int Uart_DataBufferIndex = 0; // 缓冲区索引，控制边界
int Uart_Count = 0;
int len = 0;

// WiFi credentials
const char *ssid = "YOUR_WIFI_SSID";         // Replace with your WiFi name
const char *password = "YOUR_WIFI_PASSWORD"; // Replace with your WiFi password

// MQTT Broker settings
const int mqtt_port = 8883;                                       // MQTT port (TLS)
const char *mqtt_broker = "YOUR_EMQX_BROKER.example.com";         // EMQX broker endpoint
const char *mqtt_publish_topic = "esp8266/tx";                    // MQTT topic for publishing
const char *mqtt_subscribe_topic = "esp8266/rx";                  // MQTT topic for subscribing
const char *mqtt_username = "YOUR_MQTT_USERNAME";                 // MQTT username for authentication
const char *mqtt_password = "YOUR_MQTT_PASSWORD";                 // MQTT password for authentication

// NTP Server settings
const char *ntp_server = "ntp1.aliyun.com";
const char *ntp_server_backup = "0.cn.pool.ntp.org";        // 备用 NTP 服务器 1
const char *ntp_server_backup2 = "time1.cloud.tencent.com"; // 备用 NTP 服务器 2
// const char *ntp_server = "ntp1.aliyun.com";
// const char *ntp_server_backup = "0.cn.pool.ntp.org"; // 备用 NTP 服务器 1
// const char *ntp_server_backup2 = "pool.ntp.org";     // 备用 NTP 服务器 2

const long gmt_offset_sec = 8 * 3600; // 中国时区 UTC+8
const int daylight_offset_sec = 0;    // Daylight saving time offset in seconds

// EMQX MQTT client
EMQX_MQTT *mqtt_client;

void connectWiFi();
void syncTime();
void Uart_RxDataHandle(char *data);

void connectToWiFi()
{
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("Connected to WiFi");
}

void syncTime()
{
  configTime(gmt_offset_sec, daylight_offset_sec, ntp_server, ntp_server_backup, ntp_server_backup2);
  Serial.print("Waiting for NTP time sync: ");
  while (time(nullptr) < 8 * 3600 * 2)
  {
    delay(1000);
    Serial.print(".");
  }
  Serial.println("Time synchronized");
  struct tm timeinfo;
  delay(600);
  if (getLocalTime(&timeinfo))
  {
    char time_str[20];
    strftime(time_str, sizeof(time_str), "%Y%m%d %H:%M:%S", &timeinfo);
    Serial.print("time:");
    Serial.println(time_str);
  }
  else
  {
    Serial.println("Failed to obtain local time");
  }
}

void setup()
{
  Serial.setRxBufferSize(512);
  Serial.begin(115200);
  connectToWiFi();
  syncTime(); // X.509 validation requires synchronization time
  // Create EMQX MQTT client instance
  mqtt_client = new EMQX_MQTT(ssid, password,
                              mqtt_broker, mqtt_port,
                              mqtt_publish_topic, mqtt_subscribe_topic,
                              mqtt_username, mqtt_password,
                              ntp_server, ntp_server_backup, ntp_server_backup2, gmt_offset_sec, daylight_offset_sec);

  // Setup the MQTT client
  mqtt_client->setup();

  // // MQTT max payload test
  // {
  //   const int test_size = 4096;
  //   char *big_msg = new char[test_size + 1];
  //   memset(big_msg, 'A', test_size);
  //   big_msg[test_size] = '\0';
  //   Serial.printf("[TEST] Publishing %d bytes...\n", test_size);
  //   bool ok = mqtt_client->publish(big_msg);
  //   Serial.printf("[TEST] Publish result: %s\n", ok ? "SUCCESS" : "FAILED");
  //   delete[] big_msg;
  //   Serial.printf("[TEST] Free heap after publish: %d bytes\n", ESP.getFreeHeap());
  // }
}

void loop()
{
  // 检查串口是否有数据可读
  if (Serial.available() > 0)
  {
    while (1)
    {
      len = Serial.available();
      if (len > 0)
      {
        Uart_Count = 39;
        int remaining = DATA_BUFFER_SIZE - Uart_DataBufferIndex;
        if (remaining <= 0)
        {
          break;
        }
        if (len > remaining)
        {
          len = remaining;
        }
        Serial.readBytes(Uart_DataBuffer + Uart_DataBufferIndex, len);
        Uart_DataBufferIndex += len;
      }
      else
      {
        Uart_Count--;
        if (Uart_Count <= 0)
        {
          break;
        }
      }
      delayMicroseconds(100); // 短暂延迟，避免过快读取
    }
    Uart_RxDataHandle(Uart_DataBuffer);
    memset(Uart_DataBuffer, 0, DATA_BUFFER_SIZE);
    Uart_DataBufferIndex = 0;
  }

  // 处理MQTT连接和消息
  mqtt_client->loop();
  delay(1); // 适当延迟，避免过于频繁的循环
}

void Uart_RxDataHandle(char *data)
{
  if (data[0] == 'm' && data[1] == 'q' && data[2] == 't' && data[3] == 't' && data[4] == ':')
  {
    if (strlen(data) > 5)
    {
      mqtt_client->publish(data + 5);
      Serial.println("OK");
    }
  }
  else if (data[0] == 't' && data[1] == 'i' && data[2] == 'm' && data[3] == 'e' && data[4] == ':')
  {
    struct tm timeinfo;
    if (getLocalTime(&timeinfo))
    {
      char time_str[20];
      strftime(time_str, sizeof(time_str), "%Y%m%d %H:%M:%S", &timeinfo);
      Serial.print("time:");
      Serial.println(time_str);
    }
    else
    {
      Serial.println("time:Failed to obtain time");
    }
  }
}