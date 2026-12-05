const mqtt = require('../../utils/mqtt.js')
const { getMqttConfig, getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    connecting: false,
    statusText: '未连接',
    host: '',
    port: '',
    username: '',
    password: '',
    subscribeTopic: '',
    publishTopic: '',
    publishMessage: '',
    messages: [],
    subscribedTopics: []
  },

  onLoad(options) {
    this.messageHandler = this.handleMqttMessage.bind(this)
    this._statusCallback = this.handleAppStatus.bind(this)
    mqtt.onMessage(this.messageHandler)
    app.onStatusChange(this._statusCallback)
    this.loadConfig()
    this.syncStatus()
  },

  onShow() {
    this.syncStatus()
    this.setData({ subscribedTopics: mqtt.getSubscribedTopics() })
  },

  onUnload() {
    mqtt.offMessage(this.messageHandler)
    app.offStatusChange(this._statusCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({
      connected,
      connecting: !connected && statusText !== '未连接',
      statusText
    })
  },

  syncStatus() {
    const { connected, statusText } = app.globalData
    this.setData({
      connected,
      connecting: !connected && statusText !== '未连接',
      statusText
    })
  },

  loadConfig() {
    const config = getMqttConfig()
    const topics = getTopics()
    this.setData({
      host: config.host,
      port: config.port.toString(),
      username: config.username || '',
      password: config.password || '',
      subscribeTopic: topics.subscribe[0] || '',
      publishTopic: topics.publish || ''
    })
  },

  handleMqttMessage(topic, message) {
    this.addMessage('received', topic, message)
  },

  onHostInput(e) {
    this.setData({ host: e.detail.value })
  },

  onPortInput(e) {
    this.setData({ port: e.detail.value })
  },

  onUsernameInput(e) {
    this.setData({ username: e.detail.value })
  },

  onPasswordInput(e) {
    this.setData({ password: e.detail.value })
  },

  onSubscribeTopicInput(e) {
    this.setData({ subscribeTopic: e.detail.value })
  },

  onPublishTopicInput(e) {
    this.setData({ publishTopic: e.detail.value })
  },

  onPublishMessageInput(e) {
    this.setData({ publishMessage: e.detail.value })
  },

  async onConnect() {
    if (this.data.connected) {
      wx.showLoading({ title: '断开中...' })
      app.setManualDisconnect(true)
      await mqtt.disconnect()
      wx.hideLoading()
      app.globalData.connected = false
      app.globalData.statusText = '未连接'
      app.notifyStatusListeners()
      this.setData({ subscribedTopics: [] })
      return
    }

    if (!this.data.host) {
      wx.showToast({ title: '请输入服务器地址', icon: 'none' })
      return
    }

    app.setManualDisconnect(false)
    app.globalData.statusText = '正在连接...'
    app.notifyStatusListeners()

    wx.showLoading({ title: '连接中...' })
    try {
      await mqtt.forceDisconnect()
      await new Promise(resolve => setTimeout(resolve, 300))
      
      const options = {
        host: this.data.host,
        port: parseInt(this.data.port) || 8083,
        username: this.data.username,
        password: this.data.password
      }
      await mqtt.connect(options)
      wx.hideLoading()
      wx.showToast({ title: '连接成功', icon: 'success' })
    } catch (err) {
      wx.hideLoading()
      app.globalData.connected = false
      app.globalData.statusText = '连接失败'
      app.notifyStatusListeners()
      wx.showToast({ title: err.message || '连接失败', icon: 'none' })
    }
  },

  async onSubscribe() {
    if (!this.data.connected) {
      wx.showToast({ title: '请先连接', icon: 'none' })
      return
    }

    if (!this.data.subscribeTopic) {
      wx.showToast({ title: '请输入订阅主题', icon: 'none' })
      return
    }

    try {
      await mqtt.subscribe(this.data.subscribeTopic)
      this.setData({ subscribedTopics: mqtt.getSubscribedTopics() })
      wx.showToast({ title: '订阅成功', icon: 'success' })
    } catch (err) {
      wx.showToast({ title: err.message || '订阅失败', icon: 'none' })
    }
  },

  async onUnsubscribe(e) {
    const topic = e.currentTarget.dataset.topic
    try {
      await mqtt.unsubscribe(topic)
      this.setData({ subscribedTopics: mqtt.getSubscribedTopics() })
      wx.showToast({ title: '取消订阅成功', icon: 'success' })
    } catch (err) {
      wx.showToast({ title: err.message || '取消订阅失败', icon: 'none' })
    }
  },

  async onPublish() {
    if (!this.data.connected) {
      wx.showToast({ title: '请先连接', icon: 'none' })
      return
    }

    if (!this.data.publishTopic) {
      wx.showToast({ title: '请输入发布主题', icon: 'none' })
      return
    }

    if (!this.data.publishMessage) {
      wx.showToast({ title: '请输入消息内容', icon: 'none' })
      return
    }

    try {
      await mqtt.publish(this.data.publishTopic, this.data.publishMessage)
      this.addMessage('sent', this.data.publishTopic, this.data.publishMessage)
      wx.showToast({ title: '发布成功', icon: 'success' })
    } catch (err) {
      wx.showToast({ title: err.message || '发布失败', icon: 'none' })
    }
  },

  addMessage(type, topic, message) {
    const messages = [...this.data.messages]
    messages.unshift({
      type,
      topic,
      message,
      time: this.formatTime()
    })
    if (messages.length > 100) {
      messages.pop()
    }
    this.setData({ messages })
  },

  onClearMessages() {
    this.setData({ messages: [] })
  },

  formatTime() {
    const d = new Date()
    return `${(d.getMonth() + 1).toString().padStart(2, '0')}-${d.getDate().toString().padStart(2, '0')} ${d.getHours().toString().padStart(2, '0')}:${d.getMinutes().toString().padStart(2, '0')}:${d.getSeconds().toString().padStart(2, '0')}`
  }
})
