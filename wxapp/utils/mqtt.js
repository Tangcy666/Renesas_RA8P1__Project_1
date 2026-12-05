const mqtt = require('./mqtt.min.js')
const { getMqttConfig, getTopics } = require('./config.js')

let client = null
let isConnected = false
let messageCallbacks = []
let statusCallbacks = []
let subscribedTopics = []

// 分割可能粘在一起的多个 JSON 字符串
// 例如: {"cmd":"event","content":"fall"}{"cmd":"event","content":"sos"}
const splitJsonMessages = (str) => {
  const results = []
  let i = 0
  const len = str.length
  while (i < len) {
    // 跳过空白字符
    while (i < len && /\s/.test(str[i])) i++
    if (i >= len) break

    // 非 { 开头的内容作为普通文本处理(如 "OK" 或 get.xxx 指令)
    if (str[i] !== '{') {
      let end = str.indexOf('{', i)
      if (end === -1) end = len
      const text = str.slice(i, end).trim()
      if (text) results.push(text)
      i = end
      continue
    }

    // 通过括号匹配找到完整 JSON 对象的结束位置
    let depth = 0
    let inString = false
    let escape = false
    const start = i
    while (i < len) {
      const ch = str[i]
      if (escape) {
        escape = false
      } else if (ch === '\\') {
        escape = true
      } else if (ch === '"') {
        inString = !inString
      } else if (!inString) {
        if (ch === '{') depth++
        else if (ch === '}') {
          depth--
          if (depth === 0) {
            i++
            break
          }
        }
      }
      i++
    }
    results.push(str.slice(start, i).trim())
  }
  return results
}

const connect = (options = {}) => {
  return new Promise((resolve, reject) => {
    if (client && isConnected) {
      resolve({ success: true, message: '已连接' })
      return
    }

    const config = { ...getMqttConfig(), ...options }
    const url = `wxs://${config.host}:${config.port}${config.path}`

    const timeoutId = setTimeout(() => {
      reject({ success: false, message: '连接超时' })
    }, config.connectTimeout || 30000)

    try {
      client = mqtt.connect(url, {
        clientId: config.clientId + '_' + Date.now(),
        username: config.username || undefined,
        password: config.password || undefined,
        keepalive: config.keepalive,
        clean: config.clean,
        reconnectPeriod: 0,
        connectTimeout: config.connectTimeout
      })

      client.on('connect', () => {
        clearTimeout(timeoutId)
        isConnected = true
        notifyStatusCallbacks('connected', 'MQTT连接成功')
        resolve({ success: true, message: '连接成功' })
      })

      client.on('message', (topic, payload) => {
        const message = payload.toString()
        const parts = splitJsonMessages(message)
        if (parts.length <= 1) {
          // 单条消息或非 JSON 文本,原样传递
          notifyMessageCallbacks(topic, message)
        } else {
          // 多条 JSON 粘在一起,逐条分发
          parts.forEach(part => {
            if (part) notifyMessageCallbacks(topic, part)
          })
        }
      })

      client.on('error', (err) => {
        clearTimeout(timeoutId)
        isConnected = false
        notifyStatusCallbacks('error', `连接错误: ${err.message}`)
        reject({ success: false, message: err.message })
      })

      client.on('close', () => {
        clearTimeout(timeoutId)
        isConnected = false
        notifyStatusCallbacks('disconnected', '连接已断开')
      })

      client.on('offline', () => {
        isConnected = false
        notifyStatusCallbacks('offline', '连接离线')
      })

    } catch (err) {
      clearTimeout(timeoutId)
      isConnected = false
      reject({ success: false, message: err.message })
    }
  })
}

const notifyMessageCallbacks = (topic, message) => {
  messageCallbacks.forEach(callback => {
    if (callback && typeof callback === 'function') {
      try {
        callback(topic, message)
      } catch (err) {
        console.error('消息回调执行错误:', err)
      }
    }
  })
}

const notifyStatusCallbacks = (status, text) => {
  statusCallbacks.forEach(callback => {
    if (callback && typeof callback === 'function') {
      try {
        callback(status, text)
      } catch (err) {
        console.error('状态回调执行错误:', err)
      }
    }
  })
}

const forceDisconnect = () => {
  return new Promise((resolve) => {
    if (client) {
      try {
        client.removeAllListeners()
        client.end(true)
      } catch (err) {
        console.error('强制断开连接错误:', err)
      }
      client = null
      isConnected = false
      subscribedTopics = []
    }
    resolve({ success: true, message: '已强制断开' })
  })
}

const disconnect = () => {
  return new Promise((resolve) => {
    if (client) {
      client.end(false, () => {
        client = null
        isConnected = false
        subscribedTopics = []
        notifyStatusCallbacks('disconnected', '已断开连接')
        resolve({ success: true, message: '已断开连接' })
      })
    } else {
      resolve({ success: true, message: '未连接' })
    }
  })
}

const subscribe = (topic, options = {}) => {
  return new Promise((resolve, reject) => {
    if (!client || !isConnected) {
      reject({ success: false, message: '未连接到MQTT服务器' })
      return
    }

    client.subscribe(topic, options, (err) => {
      if (err) {
        reject({ success: false, message: `订阅失败: ${err.message}` })
      } else {
        if (!subscribedTopics.includes(topic)) {
          subscribedTopics.push(topic)
        }
        resolve({ success: true, message: `订阅成功: ${topic}` })
      }
    })
  })
}

const unsubscribe = (topic) => {
  return new Promise((resolve, reject) => {
    if (!client || !isConnected) {
      reject({ success: false, message: '未连接到MQTT服务器' })
      return
    }

    client.unsubscribe(topic, (err) => {
      if (err) {
        reject({ success: false, message: `取消订阅失败: ${err.message}` })
      } else {
        subscribedTopics = subscribedTopics.filter(t => t !== topic)
        resolve({ success: true, message: `取消订阅成功: ${topic}` })
      }
    })
  })
}

const publish = (topic, message, options = {}) => {
  return new Promise((resolve, reject) => {
    if (!client || !isConnected) {
      reject({ success: false, message: '未连接到MQTT服务器' })
      return
    }

    client.publish(topic, message, options, (err) => {
      if (err) {
        reject({ success: false, message: `发布失败: ${err.message}` })
      } else {
        resolve({ success: true, message: `发布成功` })
      }
    })
  })
}

const onMessage = (callback) => {
  if (callback === null) {
    messageCallbacks = []
  } else if (typeof callback === 'function') {
    if (!messageCallbacks.includes(callback)) {
      messageCallbacks.push(callback)
    }
  }
}

const offMessage = (callback) => {
  if (callback) {
    messageCallbacks = messageCallbacks.filter(cb => cb !== callback)
  } else {
    messageCallbacks = []
  }
}

const onStatusChange = (callback) => {
  if (callback === null) {
    statusCallbacks = []
  } else if (typeof callback === 'function') {
    if (!statusCallbacks.includes(callback)) {
      statusCallbacks.push(callback)
    }
  }
}

const offStatusChange = (callback) => {
  if (callback) {
    statusCallbacks = statusCallbacks.filter(cb => cb !== callback)
  } else {
    statusCallbacks = []
  }
}

const getConnectionStatus = () => {
  return isConnected
}

const getClient = () => {
  return client
}

const getSubscribedTopics = () => {
  return [...subscribedTopics]
}

module.exports = {
  connect,
  disconnect,
  forceDisconnect,
  subscribe,
  unsubscribe,
  publish,
  onMessage,
  offMessage,
  onStatusChange,
  offStatusChange,
  getConnectionStatus,
  getClient,
  getSubscribedTopics
}
