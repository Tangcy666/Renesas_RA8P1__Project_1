#include "EMQX_MQTT.h"

// SSL certificate for MQTT broker
const char *EMQX_MQTT::ca_cert = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDrzCCApegAwIBAgIQCDvgVpBCRrGhdWrJWZHHSjANBgkqhkiG9w0BAQUFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBD
QTAeFw0wNjExMTAwMDAwMDBaFw0zMTExMTAwMDAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IENBMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEA4jvhEXLeqKTTo1eqUKKPC3eQyaKl7hLOllsB
CSDMAZOnTjC3U/dDxGkAV53ijSLdhwZAAIEJzs4bg7/fzTtxRuLWZscFs3YnFo97
nh6Vfe63SKMI2tavegw5BmV/Sl0fvBf4q77uKNd0f3p4mVmFaG5cIzJLv07A6Fpt
43C/dxC//AH2hdmoRBBYMql1GNXRor5H4idq9Joz+EkIYIvUX7Q6hL+hqkpMfT7P
T19sdl6gSzeRntwi5m3OFBqOasv+zbMUZBfHWymeMr/y7vrTC0LUq7dBMtoM1O/4
gdW7jVg/tRvoSSiicNoxBN33shbyTApOB6jtSj1etX+jkMOvJwIDAQABo2MwYTAO
BgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4EFgQUA95QNVbR
TLtm8KPiGxvDl7I90VUwHwYDVR0jBBgwFoAUA95QNVbRTLtm8KPiGxvDl7I90VUw
DQYJKoZIhvcNAQEFBQADggEBAMucN6pIExIK+t1EnE9SsPTfrgT1eXkIoyQY/Esr
hMAtudXH/vTBH1jLuG2cenTnmCmrEbXjcKChzUyImZOMkXDiqw8cvpOp/2PV5Adg
06O/nVsJ8dWO41P0jmP6P6fbtGbfYmbW0W5BjfIttep3Sp+dWOIrWcBAI+0tKIJF
PnlUkiaY4IBIqDfv8NZ5YBberOgOzW6sRBc4L0na4UU+Krk2U886UAb3LujEV0ls
YSEY1QSteDwsOoBrp+uvFRTp2InBuThs4pFsiv9kuXclVzDAGySj4dzp30d8tbQk
CAUw7C29C79Fv1C5qfPrmAESrciIxpg0X40KPMbp1ZWVbd4=
-----END CERTIFICATE-----
)EOF";

// Constructor
EMQX_MQTT::EMQX_MQTT(
    const char *ssid, const char *password,
    const char *mqtt_broker, int mqtt_port,
    const char *mqtt_publish_topic, const char *mqtt_subscribe_topic,
    const char *mqtt_username, const char *mqtt_password,
    const char *ntp_server,
    const char *ntp_server_backup,
    const char *ntp_server_backup2,
    long gmt_offset_sec, int daylight_offset_sec)
    : ssid(ssid), password(password),
      mqtt_broker(mqtt_broker), mqtt_port(mqtt_port),
      mqtt_publish_topic(mqtt_publish_topic), mqtt_subscribe_topic(mqtt_subscribe_topic),
      mqtt_username(mqtt_username), mqtt_password(mqtt_password),
      ntp_server(ntp_server), ntp_server_backup(ntp_server_backup),
      ntp_server_backup2(ntp_server_backup2),
      gmt_offset_sec(gmt_offset_sec),
      daylight_offset_sec(daylight_offset_sec),
      mqtt_client(espClient)
{
}

void EMQX_MQTT::setup()
{
  mqtt_client.setServer(mqtt_broker, mqtt_port);
  mqtt_client.setCallback([this](char *topic, byte *payload, unsigned int length)
                          { this->mqttCallback(topic, payload, length); });
  connectToMQTT();
}



void EMQX_MQTT::connectToMQTT()
{
  BearSSL::X509List serverTrustedCA(ca_cert);
  espClient.setTrustAnchors(&serverTrustedCA);
  while (!mqtt_client.connected())
  {
    String client_id = "esp8266-client-" + String(WiFi.macAddress());
    // Serial.printf("Connecting to MQTT Broker as %s.....\n", client_id.c_str());
    if (mqtt_client.connect(client_id.c_str(), mqtt_username, mqtt_password))
    {
      // Serial.println("Connected to MQTT broker");
      subscribe();
      // Publish message upon successful connection
      publish("Hi EMQX I'm ESP8266 ^^");
    }
    else
    {
      char err_buf[128];
      espClient.getLastSSLError(err_buf, sizeof(err_buf));
      Serial.print("Failed to connect to MQTT broker, rc=");
      Serial.println(mqtt_client.state());
      Serial.print("SSL error: ");
      Serial.println(err_buf);
      delay(5000);
    }
  }
}

void EMQX_MQTT::mqttCallback(char *topic, byte *payload, unsigned int length)
{
  // Serial.print("Message received on topic: ");
  // Serial.print(topic);
  // Serial.print("]: ");
  Serial.print("mqtt:");
  for (unsigned int i = 0; i < length; i++)
  {
    Serial.print((char)payload[i]);
  }
  Serial.println();
}

void EMQX_MQTT::loop()
{
  if (!mqtt_client.connected())
  {
    connectToMQTT();
  }
  mqtt_client.loop();
}

bool EMQX_MQTT::publish(const char *message)
{
  return publish(mqtt_publish_topic, message);
}

bool EMQX_MQTT::publish(const char *topic, const char *message)
{
  if (mqtt_client.connected())
  {
    return mqtt_client.publish(topic, message);
  }
  return false;
}

void EMQX_MQTT::subscribe(const char *topic)
{
  const char *subscribe_topic = topic ? topic : mqtt_subscribe_topic;
  if (mqtt_client.connected())
  {
    mqtt_client.subscribe(subscribe_topic);
  }
}

bool EMQX_MQTT::isConnected()
{
  return mqtt_client.connected();
}