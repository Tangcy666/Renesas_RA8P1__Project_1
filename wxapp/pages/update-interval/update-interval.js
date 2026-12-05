const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    interval: '',
    loaded: false
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    app.onStatusChange(this._statusCallback)
    mqtt.onMessage(this._messageCallback)
    this.syncStatus()
    if (app.globalData.connected) {
      this.fetchInterval()
    }
  },

  onUnload() {
    app.offStatusChange(this._statusCallback)
    mqtt.offMessage(this._messageCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({ connected, statusText })
    if (connected && !this.data.loaded) {
      this.fetchInterval()
    }
  },

  syncStatus() {
    this.setData({
      connected: app.globalData.connected,
      statusText: app.globalData.statusText
    })
  },

  handleMessage(topic, message) {
    if (topic === getTopics().subscribe[0]) {
      try {
        const data = JSON.parse(message)
        if (data.cmd === 'Up_Time') {
          this.setData({
            interval: data.up_time !== undefined ? String(data.up_time) : '',
            loaded: true
          })
        } else if (data.cmd === 'OK') {
          wx.showToast({ title: '设置成功', icon: 'success' })
        }
      } catch (err) {
        console.error('JSON解析错误:', err)
      }
    }
  },

  async fetchInterval() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      const publishTopic = getTopics().publish
      await mqtt.publish(publishTopic, 'get.UpTime')
    } catch (err) {
      wx.showToast({ title: '获取失败', icon: 'none' })
    }
  },

  onIntervalInput(e) {
    this.setData({ interval: e.detail.value })
  },

  async onSetInterval() {
    const { interval } = this.data

    if (!interval) {
      wx.showToast({ title: '请输入更新间隔', icon: 'none' })
      return
    }

    const val = parseInt(interval)

    if (isNaN(val) || val < 1) {
      wx.showToast({ title: '请输入有效数字(≥1)', icon: 'none' })
      return
    }

    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }

    try {
      const publishTopic = getTopics().publish
      const msg = `set.UpTime(${val})`
      await mqtt.publish(publishTopic, msg)
      wx.showLoading({ title: '设置中...' })
      setTimeout(() => {
        wx.hideLoading()
      }, 2000)
    } catch (err) {
      wx.showToast({ title: '设置失败', icon: 'none' })
    }
  }
})
