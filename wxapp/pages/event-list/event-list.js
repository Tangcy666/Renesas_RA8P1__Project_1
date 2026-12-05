const app = getApp()
const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

Page({
  data: {
    alarms: [],
    fetching: false
  },

  onLoad() {
    this._alarmCallback = this.handleAppAlarm.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    this._fetchRetryTimer = null
    app.onAlarmChange(this._alarmCallback)
    mqtt.onMessage(this._messageCallback)
    this.setData({ alarms: app.globalData.alarms })
  },

  onShow() {
    this.setData({ alarms: app.globalData.alarms })
    app.markAlarmsRead()
  },

  onUnload() {
    this.clearFetchRetry()
    app.offAlarmChange(this._alarmCallback)
    mqtt.offMessage(this._messageCallback)
  },

  handleAppAlarm(_alarm, alarms) {
    this.setData({ alarms })
  },

  // 监听 MQTT 消息,收到 OK 时停止重发并提示
  handleMessage(topic, message) {
    if (topic !== getTopics().subscribe[0]) return
    try {
      const data = JSON.parse(message)
      if (data.cmd === 'OK') {
        const wasRetrying = !!this._fetchRetryTimer
        this.clearFetchRetry()
        if (wasRetrying && this.data.fetching) {
          this.setData({ fetching: false })
          wx.showToast({ title: '设备已接收到指令', icon: 'none' })
        }
      }
    } catch (err) {
      // 非 JSON 文本(如 OK),忽略
    }
  },

  async onFetchEvents() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    if (this.data.fetching) return
    try {
      this.setData({ fetching: true })
      await mqtt.publish(getTopics().publish, 'get.event')
      this.startFetchRetry()
      // 15 秒未收到 OK 则停止重发
      if (this._fetchTimeoutTimer) clearTimeout(this._fetchTimeoutTimer)
      this._fetchTimeoutTimer = setTimeout(() => {
        this.clearFetchRetry()
        if (this.data.fetching) {
          this.setData({ fetching: false })
          wx.showToast({ title: '请求超时', icon: 'none' })
        }
      }, 15000)
    } catch (err) {
      this.setData({ fetching: false })
      wx.showToast({ title: '发送失败', icon: 'none' })
    }
  },

  // 指令重发:未收到 OK 则每 1s 重发一次
  startFetchRetry() {
    this.clearFetchRetry()
    this._fetchRetryTimer = setInterval(() => {
      if (!this.data.fetching) {
        this.clearFetchRetry()
        return
      }
      mqtt.publish(getTopics().publish, 'get.event').catch(() => {})
    }, 2000)
  },

  clearFetchRetry() {
    if (this._fetchRetryTimer) {
      clearInterval(this._fetchRetryTimer)
      this._fetchRetryTimer = null
    }
    if (this._fetchTimeoutTimer) {
      clearTimeout(this._fetchTimeoutTimer)
      this._fetchTimeoutTimer = null
    }
  },

  clearAll() {
    if (this.data.alarms.length === 0) return
    wx.showModal({
      title: '清空事件',
      content: '确定要清空所有事件记录吗?',
      confirmColor: '#ff4757',
      success: (res) => {
        if (res.confirm) {
          app.clearAlarms()
          this.setData({ alarms: [] })
        }
      }
    })
  }
})
