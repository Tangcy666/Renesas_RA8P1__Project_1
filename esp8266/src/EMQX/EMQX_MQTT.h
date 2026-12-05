#ifndef EMQX_MQTT_H
#define EMQX_MQTT_H

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <time.h>

class EMQX_MQTT
{
private:

  const char *ssid;
  const char *password;


  // MQTT Broker settings
  const char *mqtt_broker;
  const int mqtt_port;
  const char *mqtt_publish_topic;   // Topic for publishing messages
  const char *mqtt_subscribe_topic; // Topic for subscribing to messages
  const char *mqtt_username;
  const char *mqtt_password;

  // NTP Server settings
  const char *ntp_server;
  const char *ntp_server_backup;  // 备用 NTP 服务器 1
  const char *ntp_server_backup2; // 备用 NTP 服务器 2
  const long gmt_offset_sec;
  const int daylight_offset_sec;

  // SSL certificate
  static const char *ca_cert;

  // WiFi and MQTT clients
  BearSSL::WiFiClientSecure espClient;
  PubSubClient mqtt_client;

  // Private methods
  void mqttCallback(char *topic, byte *payload, unsigned int length);

public:
  // Constructor
  EMQX_MQTT(
      const char *ssid, const char *password,
      const char *mqtt_broker, int mqtt_port,
      const char *mqtt_publish_topic, const char *mqtt_subscribe_topic,
      const char *mqtt_username, const char *mqtt_password,
      const char *ntp_server = "pool.ntp.org",
      const char *ntp_server_backup = "time.google.com",
      const char *ntp_server_backup2 = "time.windows.com",
      long gmt_offset_sec = 0, int daylight_offset_sec = 0);

  // Public methods
  void setup();
  void connectToMQTT();
  void loop();
  bool publish(const char *message);
  bool publish(const char *topic, const char *message);
  void subscribe(const char *topic = nullptr);
  bool isConnected();
};

#endif