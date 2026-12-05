const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    sensorData: {
      temp: '--',
      humi: '--',
      light: '--',
      gas: '--'
    },
    updateTime: '--'
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    app.onStatusChange(this._statusCallback)
    mqtt.onMessage(this._messageCallback)
    this.loadCache()
    this.syncStatus()
  },

  onShow() {
    this.syncStatus()
  },

  onUnload() {
    this.saveCache()
    app.offStatusChange(this._statusCallback)
    mqtt.offMessage(this._messageCallback)
  },

  onHide() {
    this.saveCache()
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

  handleMessage(topic, message) {
    if (topic === getTopics().subscribe[0]) {
      try {
        const data = JSON.parse(message)
        if (data.cmd !== 'env') return
        const now = new Date()
        const timeStr = `${(now.getMonth() + 1).toString().padStart(2, '0')}-${now.getDate().toString().padStart(2, '0')} ${now.getHours().toString().padStart(2, '0')}:${now.getMinutes().toString().padStart(2, '0')}:${now.getSeconds().toString().padStart(2, '0')}`
        const oldData = this.data.sensorData
        this.setData({
          sensorData: {
            temp: data.temp && data.temp !== 0 && data.temp !== -1 ? data.temp.toFixed(1) : oldData.temp,
            humi: data.humi && data.humi !== 0 && data.humi !== -1 ? data.humi.toFixed(1) : oldData.humi,
            light: data.light && data.light !== 0 && data.light !== -1 ? data.light : oldData.light,
            gas: data.gas !== undefined && data.gas !== 0 && data.gas !== -1 ? data.gas : oldData.gas
          },
          updateTime: timeStr
        })
        this.saveCache()
      } catch (err) {
        console.error('JSON解析错误:', err)
      }
    }
  },

  saveCache() {
    try {
      const { sensorData, updateTime } = this.data
      wx.setStorageSync('sensorCache', { sensorData, updateTime })
    } catch (e) {
      console.error('缓存保存失败:', e)
    }
  },

  loadCache() {
    try {
      const cache = wx.getStorageSync('sensorCache')
      if (cache && cache.sensorData) {
        this.setData({
          sensorData: cache.sensorData,
          updateTime: cache.updateTime || '--'
        })
      }
    } catch (e) {
      console.error('缓存加载失败:', e)
    }
  }
})
