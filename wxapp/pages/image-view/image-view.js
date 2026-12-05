const mqtt = require('../../utils/mqtt.js')
const { getTopics } = require('../../utils/config.js')

const app = getApp()

Page({
  data: {
    connected: false,
    statusText: '未连接',
    latest: null,          // 最新图像 { src, time, sortTs }
    images: [],            // 历史图像列表(降序)
    loading: false,        // 异常图像请求中
    snapshotLoading: false, // 抓拍请求中
    receiving: false,      // 分帧接收中
    frameProgress: 0,      // 已接收帧数
    frameTotal: 0,         // 本张图总帧数
    framePercent: 0        // 接收百分比
  },

  onLoad() {
    this._statusCallback = this.handleAppStatus.bind(this)
    this._messageCallback = this.handleMessage.bind(this)
    // 分帧会话状态(不进 data,避免触发渲染)
    this._frames = {}           // { frame_index: content(hex) }
    this._frameSession = null   // { time, frame_total, data_len_total }
    this._frameCount = 0
    // 指令重发定时器(未收到 OK 时每 1s 重发)
    this._captureRetryTimer = null
    this._snapshotRetryTimer = null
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
    this.clearCaptureRetry()
    this.clearSnapshotRetry()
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

  // 分帧 JPEG 接收处理
  // 协议: { cmd:'jpeg', frame_index, frame_total, frame_len, data_len_total, content(base64), time }
  handleMessage(topic, message) {
    if (topic !== getTopics().subscribe[0]) return
    try {
      const data = JSON.parse(message)
      // 收到设备应答,停止指令重发
      if (data.cmd === 'OK') {
        const wasRetrying = this._captureRetryTimer || this._snapshotRetryTimer
        this.clearCaptureRetry()
        this.clearSnapshotRetry()
        if (wasRetrying) {
          wx.showToast({ title: '设备已接收到指令', icon: 'none' })
        }
        return
      }
      if (data.cmd !== 'jpeg') return

      const { frame_index, frame_total, content, time, data_len_total } = data
      if (frame_index === undefined || frame_total === undefined || !content) return

      // 用 time 区分会话:time 变化视为新一张图
      if (!this._frameSession || this._frameSession.time !== time) {
        this._frameSession = { time, frame_total, data_len_total: data_len_total || 0 }
        this._frames = {}
        this._frameCount = 0
      }

      // 同一帧重复推送时覆盖,不重复计数
      if (this._frames[frame_index] === undefined) {
        this._frameCount++
      }
      this._frames[frame_index] = content

      this.setData({
        receiving: true,
        frameProgress: this._frameCount,
        frameTotal: frame_total,
        framePercent: frame_total > 0 ? Math.round(this._frameCount / frame_total * 100) : 0
      })

      // 收齐所有帧则组装
      if (this._frameCount >= frame_total) {
        this.assembleImage()
      }
    } catch (err) {
      console.error('JPEG 帧解析错误:', err)
    }
  },

  // 组装所有帧:每帧 base64 解码为二进制 -> 拼接二进制 -> 整体编码 base64
  assembleImage() {
    const session = this._frameSession
    if (!session) return

    // 按 frame_index 升序解码每帧为 ArrayBuffer 并拼接
    const indices = Object.keys(this._frames).map(Number).sort((a, b) => a - b)
    const buffers = []
    let totalLen = 0
    for (const i of indices) {
      const buf = wx.base64ToArrayBuffer(this._frames[i])
      buffers.push(buf)
      totalLen += buf.byteLength
    }

    console.log('图像组装完成,字节数:', totalLen)

    // 可选:与 data_len_total 校验
    if (session.data_len_total && totalLen !== session.data_len_total) {
      console.warn(`图像长度不匹配: 实际 ${totalLen} / 预期 ${session.data_len_total}`)
    }

    // 合并所有 ArrayBuffer
    const merged = new Uint8Array(totalLen)
    let offset = 0
    for (const buf of buffers) {
      merged.set(new Uint8Array(buf), offset)
      offset += buf.byteLength
    }

    const base64 = wx.arrayBufferToBase64(merged.buffer)
    const src = `data:image/jpeg;base64,${base64}`

    const timeStr = this.formatTime(session.time)
    const sortTs = this.parseTs(session.time)
    const image = { src, time: timeStr, sortTs }

    // 同一时间戳去重
    const list = [image, ...this.data.images.filter(i => i.sortTs !== sortTs)]
    // 限制最多 20 张(base64 数据较大,减少内存占用)
    if (list.length > 20) list.length = 20

    this.setData({
      latest: image,
      images: list,
      receiving: false,
      loading: false,
      snapshotLoading: false,
      frameProgress: 0,
      frameTotal: 0,
      framePercent: 0
    })
    this.saveCache()

    // 重置会话
    this._frameSession = null
    this._frames = {}
    this._frameCount = 0
  },

  // 设备时间 "YYYYMMDD HH:mm:ss" -> "YYYY-MM-DD HH:mm:ss"
  formatTime(timeStr) {
    if (typeof timeStr !== 'string') return this.localTime()
    const m = timeStr.match(/(\d{4})(\d{2})(\d{2})\s+(\d{2}):(\d{2}):(\d{2})/)
    if (m) return `${m[1]}-${m[2]}-${m[3]} ${m[4]}:${m[5]}:${m[6]}`
    return timeStr
  },

  localTime() {
    const d = new Date()
    return `${d.getFullYear()}-${(d.getMonth() + 1).toString().padStart(2, '0')}-${d.getDate().toString().padStart(2, '0')} ${d.getHours().toString().padStart(2, '0')}:${d.getMinutes().toString().padStart(2, '0')}:${d.getSeconds().toString().padStart(2, '0')}`
  },

  parseTs(timeStr) {
    if (typeof timeStr !== 'string') return Date.now()
    const m = timeStr.match(/(\d{4})(\d{2})(\d{2})\s+(\d{2}):(\d{2}):(\d{2})/)
    if (m) return new Date(m[1], parseInt(m[2]) - 1, m[3], m[4], m[5], m[6]).getTime()
    return Date.now()
  },

  // 请求设备获取最后一次异常图像
  async onCapture() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      this.setData({ loading: true })
      await mqtt.publish(getTopics().publish, 'get.LAST_ERR_IMG')
      this.startCaptureRetry()
      // 15 秒未收到完整图像则关闭 loading 并停止重发
      if (this._captureTimer) clearTimeout(this._captureTimer)
      this._captureTimer = setTimeout(() => {
        this.clearCaptureRetry()
        if (this.data.loading) {
          this.setData({ loading: false })
          wx.showToast({ title: '获取超时', icon: 'none' })
        }
      }, 15000)
    } catch (err) {
      this.setData({ loading: false })
      wx.showToast({ title: '请求失败', icon: 'none' })
    }
  },

  // 异常图像指令重发:未收到 OK 则每 1s 重发一次
  startCaptureRetry() {
    this.clearCaptureRetry()
    this._captureRetryTimer = setInterval(() => {
      if (!this.data.loading) {
        this.clearCaptureRetry()
        return
      }
      mqtt.publish(getTopics().publish, 'get.LAST_ERR_IMG').catch(() => {})
    }, 2000)
  },

  clearCaptureRetry() {
    if (this._captureRetryTimer) {
      clearInterval(this._captureRetryTimer)
      this._captureRetryTimer = null
    }
  },

  // 请求设备立即抓拍一张图像
  async onSnapshot() {
    if (!mqtt.getConnectionStatus()) {
      wx.showToast({ title: 'MQTT未连接', icon: 'none' })
      return
    }
    try {
      this.setData({ snapshotLoading: true })
      await mqtt.publish(getTopics().publish, 'get.IMG')
      this.startSnapshotRetry()
      // 15 秒未收到完整图像则关闭 loading 并停止重发
      if (this._snapshotTimer) clearTimeout(this._snapshotTimer)
      this._snapshotTimer = setTimeout(() => {
        this.clearSnapshotRetry()
        if (this.data.snapshotLoading) {
          this.setData({ snapshotLoading: false })
          wx.showToast({ title: '抓拍超时', icon: 'none' })
        }
      }, 15000)
    } catch (err) {
      this.setData({ snapshotLoading: false })
      wx.showToast({ title: '请求失败', icon: 'none' })
    }
  },

  // 抓拍指令重发:未收到 OK 则每 1s 重发一次
  startSnapshotRetry() {
    this.clearSnapshotRetry()
    this._snapshotRetryTimer = setInterval(() => {
      if (!this.data.snapshotLoading) {
        this.clearSnapshotRetry()
        return
      }
      mqtt.publish(getTopics().publish, 'get.IMG').catch(() => {})
    }, 2000)
  },

  clearSnapshotRetry() {
    if (this._snapshotRetryTimer) {
      clearInterval(this._snapshotRetryTimer)
      this._snapshotRetryTimer = null
    }
  },

  // 预览大图
  onPreview(e) {
    const idx = e.currentTarget.dataset.index
    const list = (idx === -1 && this.data.latest)
      ? [this.data.latest, ...this.data.images]
      : this.data.images
    const urls = list.map(i => i.src)
    const current = idx === -1 ? urls[0] : urls[idx]
    wx.previewImage({ current, urls })
  },

  // 保存到相册
  // src 是 data URI(base64),需先写成临时文件再保存
  onSave(e) {
    const src = e.currentTarget.dataset.src
    if (!src) return

    wx.showLoading({ title: '保存中...' })
    const base64 = src.replace(/^data:image\/\w+;base64,/, '')
    const fs = wx.getFileSystemManager()
    const path = `${wx.env.USER_DATA_PATH}/save_${Date.now()}.jpg`
    fs.writeFile({
      filePath: path,
      data: base64,
      encoding: 'base64',
      success: () => {
        wx.saveImageToPhotosAlbum({
          filePath: path,
          success: () => {
            wx.hideLoading()
            wx.showToast({ title: '已保存到相册', icon: 'success' })
            // 清理临时文件
            try { fs.unlinkSync(path) } catch (e) {}
          },
          fail: (err) => {
            wx.hideLoading()
            try { fs.unlinkSync(path) } catch (e) {}
            if (err.errMsg && err.errMsg.indexOf('auth deny') >= 0) {
              wx.showModal({
                title: '提示',
                content: '需要相册权限才能保存图片，是否前往设置开启？',
                success: (res) => {
                  if (res.confirm) wx.openSetting()
                }
              })
            } else {
              wx.showToast({ title: '保存失败', icon: 'none' })
            }
          }
        })
      },
      fail: () => {
        wx.hideLoading()
        wx.showToast({ title: '保存失败', icon: 'none' })
      }
    })
  },

  // 清空历史
  onClear() {
    if (this.data.images.length === 0) return
    wx.showModal({
      title: '清空图像',
      content: '确定要清空所有历史图像吗?',
      confirmColor: '#ff4757',
      success: (res) => {
        if (res.confirm) {
          this.setData({ latest: null, images: [] })
          this.saveCache()
        }
      }
    })
  },

  saveCache() {
    try {
      wx.setStorageSync('imageCache', {
        latest: this.data.latest,
        images: this.data.images
      })
    } catch (e) {
      console.error('图像缓存保存失败:', e)
    }
  },

  loadCache() {
    try {
      const cache = wx.getStorageSync('imageCache')
      if (!cache) return
      const images = Array.isArray(cache.images) ? cache.images : []
      const latest = cache.latest || (images.length > 0 ? images[0] : null)
      this.setData({ latest, images })
    } catch (e) {
      console.error('图像缓存加载失败:', e)
    }
  }
})
