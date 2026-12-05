// app.js
const mqtt = require('./utils/mqtt.js')
const { getMqttConfig, getTopics } = require('./utils/config.js')

App({
  onLaunch() {
    this.initMqtt()
    this.initEventListener()
  },

  globalData: {
    connected: false,
    statusText: '未连接',
    alarms: [],
    unreadCount: 0
  },

  reconnectTimer: null,
  _countdown: null,
  _statusListeners: [],
  _alarmListeners: [],
  _manualDisconnect: false,

  initMqtt() {
    mqtt.onStatusChange(this.handleMqttStatus.bind(this))
    mqtt.onMessage(this.handleMqttMessage.bind(this))
    this.autoConnect()
  },

  initEventListener() {
    try {
      const cache = wx.getStorageSync('alarmsCache')
      if (Array.isArray(cache)) {
        this.globalData.alarms = cache
      }
      const unread = wx.getStorageSync('alarmsUnread')
      if (typeof unread === 'number') {
        this.globalData.unreadCount = unread
      }
    } catch (e) {
      console.error('事件缓存加载失败:', e)
    }
  },

  handleMqttMessage(topic, message) {
    if (topic !== getTopics().subscribe[0]) return
    try {
      const data = JSON.parse(message)
      if (data.cmd !== 'event') return
      this.handleAlarm(data.content, data.time)
    } catch (err) {
      console.error('事件解析错误:', err)
    }
  },

  handleAlarm(content, timeStr) {
    content = (content || '').toLowerCase()
    const alarmMap = {
      'fall': '检测到跌倒',
      'gas_leak': '检测到可燃气体或烟雾',
      'fire': '检测到火灾',
      'alarm': '检测到呼救和报警声',
      'break': '检测到玻璃破损声',
      'move': '检测到设备被移动',
      'light_high': '检测到光照异常高,影响摄像头正常工作',
      'temp_outside': '温度超出设定范围',
      'sos': '收到紧急求救信号'
    }
    const typeMap = {
      'fall': 'fall',
      'gas_leak': 'gas_leak',
      'fire': 'fire',
      'alarm': 'alarm',
      'break': 'break',
      'move': 'move',
      'light_high': 'light_high',
      'temp_outside': 'temp_outside',
      'sos': 'sos'
    }
    const text = alarmMap[content] || content
    const type = typeMap[content] || content

    // 解析时间字符串,支持 "YYYYMMDD HH:mm:ss" 格式
    let displayTime, sortTs
    if (timeStr && typeof timeStr === 'string') {
      const m = timeStr.match(/(\d{4})(\d{2})(\d{2})\s+(\d{2}):(\d{2}):(\d{2})/)
      if (m) {
        const d = new Date(m[1], parseInt(m[2]) - 1, m[3], m[4], m[5], m[6])
        displayTime = `${m[1]}-${m[2]}-${m[3]} ${m[4]}:${m[5]}:${m[6]}`
        sortTs = d.getTime()
      } else {
        displayTime = timeStr
        sortTs = Date.now()
      }
    } else {
      displayTime = this.formatTime(true)
      sortTs = Date.now()
    }

    // 判断事件是否在近一分钟内发生(读取本地时间对比)
    const fresh = (Date.now() - sortTs) <= 60 * 1000
    const alarm = { type, content, text, time: displayTime, sortTs, fresh }

    const alarms = [...this.globalData.alarms]
    // 用 type + time 去重,避免同一事件被 MQTT 重复推送时重复入库
    const existing = alarms.findIndex(a => a.type === type && a.time === displayTime)
    const isNew = existing < 0
    if (existing >= 0) {
      alarms[existing] = alarm
    } else {
      alarms.unshift(alarm)
    }
    // 按时间降序排序(新的在最上面)
    alarms.sort((a, b) => (b.sortTs || 0) - (a.sortTs || 0))
    // 限制最多保留 128 条
    if (alarms.length > 128) alarms.length = 128
    this.globalData.alarms = alarms
    if (isNew) {
      this.globalData.unreadCount = (this.globalData.unreadCount || 0) + 1
    }
    this.saveAlarmsCache()
    this.notifyAlarmListeners(alarm)

    if (fresh) {
      wx.vibrateLong()
    }
  },

  formatTime(withYear) {
    const d = new Date()
    const year = withYear ? `${d.getFullYear()}-` : ''
    return `${year}${(d.getMonth() + 1).toString().padStart(2, '0')}-${d.getDate().toString().padStart(2, '0')} ${d.getHours().toString().padStart(2, '0')}:${d.getMinutes().toString().padStart(2, '0')}:${d.getSeconds().toString().padStart(2, '0')}`
  },

  saveAlarmsCache() {
    try {
      wx.setStorageSync('alarmsCache', this.globalData.alarms)
      wx.setStorageSync('alarmsUnread', this.globalData.unreadCount || 0)
    } catch (e) {
      console.error('事件缓存保存失败:', e)
    }
  },

  markAlarmsRead() {
    if (this.globalData.unreadCount === 0) return
    this.globalData.unreadCount = 0
    try {
      wx.setStorageSync('alarmsUnread', 0)
    } catch (e) {
      console.error('已读状态保存失败:', e)
    }
    this.notifyAlarmListeners(null)
  },

  clearAlarms() {
    this.globalData.alarms = []
    this.globalData.unreadCount = 0
    this.saveAlarmsCache()
    this.notifyAlarmListeners(null)
  },

  onAlarmChange(callback) {
    if (typeof callback === 'function' && !this._alarmListeners.includes(callback)) {
      this._alarmListeners.push(callback)
    }
  },

  offAlarmChange(callback) {
    if (callback) {
      this._alarmListeners = this._alarmListeners.filter(cb => cb !== callback)
    }
  },

  notifyAlarmListeners(alarm) {
    this._alarmListeners.forEach(cb => {
      try { cb(alarm, this.globalData.alarms) } catch (e) { console.error(e) }
    })
  },

  handleMqttStatus(status, text) {
    if (status === 'connected') {
      this.clearReconnectTimer()
      this._manualDisconnect = false
      this.globalData.connected = true
      this.globalData.statusText = '已连接'
      this.subscribeTopics()
    } else if (status === 'disconnected' || status === 'offline' || status === 'error') {
      this.globalData.connected = false
      if (!this._manualDisconnect) {
        this.scheduleReconnect()
      } else {
        this.globalData.statusText = '未连接'
      }
    }
    this.notifyStatusListeners()
  },

  subscribeTopics() {
    const topics = getTopics().subscribe
    topics.forEach(topic => {
      mqtt.subscribe(topic).catch(err => console.error('订阅失败:', err))
    })
  },

  scheduleReconnect() {
    this.clearReconnectTimer()
    let countdown = 3
    this.globalData.statusText = `连接断开，${countdown}秒后重连`
    this.notifyStatusListeners()
    this._countdown = setInterval(() => {
      countdown--
      if (countdown <= 0) {
        clearInterval(this._countdown)
        this._countdown = null
        return
      }
      this.globalData.statusText = `连接断开，${countdown}秒后重连`
      this.notifyStatusListeners()
    }, 1000)
    this.reconnectTimer = setTimeout(() => {
      this.clearReconnectTimer()
      this.autoConnect()
    }, 3000)
  },

  async autoConnect() {
    if (mqtt.getConnectionStatus()) {
      this.globalData.connected = true
      this.globalData.statusText = '已连接'
      this.notifyStatusListeners()
      this.subscribeTopics()
      return
    }
    this.globalData.statusText = '正在连接...'
    this.notifyStatusListeners()
    try {
      await mqtt.connect(getMqttConfig())
    } catch (err) {
      this.globalData.statusText = '连接失败'
      this.notifyStatusListeners()
      this.scheduleReconnect()
    }
  },

  clearReconnectTimer() {
    if (this.reconnectTimer) {
      clearTimeout(this.reconnectTimer)
      this.reconnectTimer = null
    }
    if (this._countdown) {
      clearInterval(this._countdown)
      this._countdown = null
    }
  },

  setManualDisconnect(val) {
    this._manualDisconnect = val
    if (val) {
      this.clearReconnectTimer()
    }
  },

  onStatusChange(callback) {
    if (typeof callback === 'function' && !this._statusListeners.includes(callback)) {
      this._statusListeners.push(callback)
    }
  },

  offStatusChange(callback) {
    if (callback) {
      this._statusListeners = this._statusListeners.filter(cb => cb !== callback)
    }
  },

  notifyStatusListeners() {
    const { connected, statusText } = this.globalData
    this._statusListeners.forEach(cb => {
      try { cb(connected, statusText) } catch (e) { console.error(e) }
    })
  }
})
