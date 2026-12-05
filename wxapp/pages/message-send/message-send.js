const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    message: '',
    sending: false
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    app.onStatusChange(this._statusCallback)
    mqtt.onMessage(this._messageCallback)
    this.syncStatus()
  },

  onUnload() {
    this.clearSendRetry()
    app.offStatusChange(this._statusCallback)
    mqtt.offMessage(this._messageCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({ connected, statusText })
  },

  syncStatus() {
    this.setData({
      connected: app.globalData.connected,
      statusText: app.globalData.statusText
    })
  },

  // 监听 MQTT 消息,收到 OK 时停止重发并提示
  handleMessage(topic, message) {
    if (topic !== getTopics().subscribe[0]) return
    try {
      const data = JSON.parse(message)
      if (data.cmd === 'OK') {
        const wasRetrying = !!this._sendRetryTimer
        this.clearSendRetry()
        if (wasRetrying && this.data.sending) {
          this.setData({ sending: false })
          wx.showToast({ title: '设备已接收到指令', icon: 'none' })
        }
      }
    } catch (err) {
      // 非 JSON 文本,忽略
    }
  },

  onMessageInput(e) {
    this.setData({ message: e.detail.value })
  },

  async onSendMessage() {
    const { message, sending } = this.data

    if (sending) return

    if (!message.trim()) {
      wx.showToast({ title: '请输入消息内容', icon: 'none' })
      return
    }

    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }

    try {
      this.setData({ sending: true })
      const msg = `set.message(${message.trim()})`
      await mqtt.publish(getTopics().publish, msg)
      this.startSendRetry(msg)
      // 15 秒未收到 OK 则停止重发
      if (this._sendTimeoutTimer) clearTimeout(this._sendTimeoutTimer)
      this._sendTimeoutTimer = setTimeout(() => {
        this.clearSendRetry()
        if (this.data.sending) {
          this.setData({ sending: false })
          wx.showToast({ title: '发送超时', icon: 'none' })
        }
      }, 15000)
    } catch (err) {
      this.setData({ sending: false })
      wx.showToast({ title: '发送失败', icon: 'none' })
    }
  },

  // 指令重发:未收到 OK 则每 2s 重发一次
  startSendRetry(msg) {
    this.clearSendRetry()
    this._sendRetryTimer = setInterval(() => {
      if (!this.data.sending) {
        this.clearSendRetry()
        return
      }
      mqtt.publish(getTopics().publish, msg).catch(() => {})
    }, 2000)
  },

  clearSendRetry() {
    if (this._sendRetryTimer) {
      clearInterval(this._sendRetryTimer)
      this._sendRetryTimer = null
    }
    if (this._sendTimeoutTimer) {
      clearTimeout(this._sendTimeoutTimer)
      this._sendTimeoutTimer = null
    }
  }
})
