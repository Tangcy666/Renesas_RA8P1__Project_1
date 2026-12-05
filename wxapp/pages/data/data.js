const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    alarmPopup: null,
    alarmCount: 0
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._alarmCallback = this.handleAppAlarm.bind(this)
    app.onStatusChange(this._statusCallback)
    app.onAlarmChange(this._alarmCallback)
    this.syncStatus()
    this.setData({ alarmCount: app.globalData.unreadCount })
  },

  onShow() {
    this.syncStatus()
    this.setData({ alarmCount: app.globalData.unreadCount })
  },

  onUnload() {
    app.offStatusChange(this._statusCallback)
    app.offAlarmChange(this._alarmCallback)
  },

  handleAppStatus(connected, statusText) {
    this.setData({ connected, statusText })
  },

  handleAppAlarm(alarm, alarms) {
    this.setData({ alarmCount: app.globalData.unreadCount })
    if (alarm && alarm.fresh) {
      this.showAlarmPopup(alarm)
    }
  },

  syncStatus() {
    this.setData({
      connected: app.globalData.connected,
      statusText: app.globalData.statusText
    })
  },

  showAlarmPopup(alarm) {
    if (this._popupTimer) clearTimeout(this._popupTimer)
    this.setData({ alarmPopup: alarm })
    this._popupTimer = setTimeout(() => {
      this.setData({ alarmPopup: null })
    }, 4000)
  },

  closeAlarmPopup() {
    if (this._popupTimer) clearTimeout(this._popupTimer)
    this.setData({ alarmPopup: null })
  }
})
