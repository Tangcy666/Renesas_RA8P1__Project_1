const mqtt = require('../../utils/mqtt.js')

const app = getApp()

Page({
  data: {
    connected: false,
    connecting: false,
    statusText: '未连接'
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    app.onStatusChange(this._statusCallback)
    this.syncStatus()
  },

  onShow() {
    this.syncStatus()
  },

  onUnload() {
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

  onMoreTap() {
    wx.showActionSheet({
      itemList: ['MQTT 调试'],
      success: (res) => {
        if (res.tapIndex === 0) {
          wx.navigateTo({ url: '/pages/mqtt-debug/mqtt-debug' })
        }
      }
    })
  }
})
