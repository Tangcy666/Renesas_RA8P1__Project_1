const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    phone: '',
    loaded: false,
    soundAlarm: true
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    app.onStatusChange(this._statusCallback)
    mqtt.onMessage(this._messageCallback)
    this.syncStatus()
    if (app.globalData.connected && !this.data.loaded) {
      this.fetchPhone()
    }
  },

  onUnload() {
    app.offStatusChange(this._statusCallback)
    mqtt.offMessage(this._messageCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({ connected, statusText })
    if (connected && !this.data.loaded) {
      this.fetchPhone()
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
        if (data.cmd === 'SMS') {
          this.setData({
            phone: data.phone !== undefined ? String(data.phone) : '',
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

  async fetchPhone() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      const publishTopic = getTopics().publish
      await mqtt.publish(publishTopic, 'get.SMS')
    } catch (err) {
      wx.showToast({ title: '获取失败', icon: 'none' })
    }
  },

  onPhoneInput(e) {
    this.setData({ phone: e.detail.value })
  },

  async onSetPhone() {
    const { phone } = this.data

    if (!phone) {
      wx.showToast({ title: '请输入手机号码', icon: 'none' })
      return
    }

    // 校验手机号格式(11位数字)
    if (!/^1\d{10}$/.test(phone)) {
      wx.showToast({ title: '请输入有效的手机号', icon: 'none' })
      return
    }

    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }

    try {
      const publishTopic = getTopics().publish
      const msg = `set.SMS(${phone})`
      await mqtt.publish(publishTopic, msg)
      wx.showLoading({ title: '设置中...' })
      setTimeout(() => {
        wx.hideLoading()
      }, 2000)
    } catch (err) {
      wx.showToast({ title: '设置失败', icon: 'none' })
    }
  },

  async onTestPhone() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      const publishTopic = getTopics().publish
      await mqtt.publish(publishTopic, 'set.SMS.test')
      wx.showToast({ title: '测试指令已发送', icon: 'success' })
    } catch (err) {
      wx.showToast({ title: '发送失败', icon: 'none' })
    }
  },

  onCleanStorage() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    wx.showModal({
      title: '清空设备存储的事件',
      content: '此操作将清空设备中存储的所有事件记录,且不可恢复,确定继续吗?',
      confirmText: '清空',
      confirmColor: '#ff4757',
      success: async (res) => {
        if (!res.confirm) return
        try {
          const publishTopic = getTopics().publish
          await mqtt.publish(publishTopic, 'set.clean')
          wx.showToast({ title: '清空指令已发送', icon: 'success' })
        } catch (err) {
          wx.showToast({ title: '发送失败', icon: 'none' })
        }
      }
    })
  },

  async onSoundAlarmChange(e) {
    const enabled = e.detail.value
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      // 恢复开关状态
      this.setData({ soundAlarm: !enabled })
      return
    }
    try {
      const publishTopic = getTopics().publish
      const msg = `set.Alarm_Flag_By_Sound(${enabled ? 1 : 0})`
      await mqtt.publish(publishTopic, msg)
      this.setData({ soundAlarm: enabled })
      wx.showToast({ title: enabled ? '已开启' : '已关闭', icon: 'success' })
    } catch (err) {
      // 发送失败,恢复开关状态
      this.setData({ soundAlarm: !enabled })
      wx.showToast({ title: '设置失败', icon: 'none' })
    }
  }
})
