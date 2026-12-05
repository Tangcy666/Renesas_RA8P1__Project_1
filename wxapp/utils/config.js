const config = {
  mqtt: {
    host: 'YOUR_EMQX_BROKER.example.com',
    port: 8084,
    path: '/mqtt',
    clientId: 'wxapp_' + Math.random().toString(16).substr(2, 8),
    username: 'YOUR_MQTT_USERNAME',
    password: 'YOUR_MQTT_PASSWORD',
    keepalive: 60,
    clean: true,
    reconnectPeriod: 5000,
    connectTimeout: 30 * 1000
  },
  topics: {
    subscribe: ['esp8266/tx'],
    publish: 'esp8266/rx'
  }
}

const updateMqttConfig = (newConfig) => {
  if (newConfig) {
    config.mqtt = { ...config.mqtt, ...newConfig }
  }
}

const getMqttConfig = () => {
  return { ...config.mqtt }
}

const getTopics = () => {
  return { ...config.topics }
}

module.exports = {
  config,
  updateMqttConfig,
  getMqttConfig,
  getTopics
}
