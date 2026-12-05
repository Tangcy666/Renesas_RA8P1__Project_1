const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    temp_L: '',
    temp_H: '',
    temp_fire: '',
    gas_H: '',
    loaded: false
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    app.onStatusChange(this._statusCallback)
    mqtt.onMessage(this._messageCallback)
    this.syncStatus()
    if (app.globalData.connected && !this.data.loaded) {
      this.fetchThreshold()
    }
  },

  onUnload() {
    app.offStatusChange(this._statusCallback)
    mqtt.offMessage(this._messageCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({ connected, statusText })
    if (connected && !this.data.loaded) {
      this.fetchThreshold()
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
        if (data.cmd === 'THR') {
          this.setData({
            temp_L: data.temp_L !== undefined ? String(data.temp_L) : '',
            temp_H: data.temp_H !== undefined ? String(data.temp_H) : '',
            temp_fire: data.temp_fire !== undefined ? String(data.temp_fire) : '',
            gas_H: data.gas_H !== undefined ? String(data.gas_H) : '',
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

  async fetchThreshold() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      const publishTopic = getTopics().publish
      await mqtt.publish(publishTopic, 'get.THR')
    } catch (err) {
      wx.showToast({ title: '获取失败', icon: 'none' })
    }
  },

  onTempLInput(e) {
    this.setData({ temp_L: e.detail.value })
  },

  onTempHInput(e) {
    this.setData({ temp_H: e.detail.value })
  },

  onGasHInput(e) {
    this.setData({ gas_H: e.detail.value })
  },

  onTempFireInput(e) {
    this.setData({ temp_fire: e.detail.value })
  },

  async onSetThreshold() {
    const { temp_L, temp_H, temp_fire, gas_H } = this.data

    if (!temp_L || !temp_H || !temp_fire || !gas_H) {
      wx.showToast({ title: '请填写完整', icon: 'none' })
      return
    }

    const tl = parseFloat(temp_L)
    const th = parseFloat(temp_H)
    const tf = parseFloat(temp_fire)
    const gh = parseFloat(gas_H)

    if (isNaN(tl) || isNaN(th) || isNaN(tf) || isNaN(gh)) {
      wx.showToast({ title: '请输入有效数字', icon: 'none' })
      return
    }

    if (tl >= th) {
      wx.showToast({ title: '温度下限需小于上限', icon: 'none' })
      return
    }

    if (tf <= th) {
      wx.showToast({ title: '火灾温度需大于上限', icon: 'none' })
      return
    }

    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }

    try {
      const publishTopic = getTopics().publish
      const msg = `set.THR(${tl},${th},${tf},${gh})`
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
