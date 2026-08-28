<script setup>
import { computed, onMounted, ref } from 'vue';
import { useRouter } from 'vue-router';
import TipComponent from '../components/TipComponent.vue';
import { deviceStore } from '../stores/store';

const timezones = [
  // North America
  'EST5EDT,M3.2.0,M11.1.0',           // US Eastern Time
  'CST6CDT,M3.2.0,M11.1.0',           // US Central Time  
  'MST7MDT,M3.2.0,M11.1.0',           // US Mountain Time
  'PST8PDT,M3.2.0,M11.1.0',           // US Pacific Time
  'AKST9AKDT,M3.2.0,M11.1.0',         // Alaska Time
  'HST10',                             // Hawaii Time (no DST)
  'AST4ADT,M3.2.0,M11.1.0',           // Atlantic Time
  'NST3:30NDT,M3.2.0,M11.1.0',        // Newfoundland Time
  
  // Europe
  'GMT0BST,M3.5.0/1,M10.5.0',         // UK - London
  'CET-1CEST,M3.5.0,M10.5.0/3',       // Central Europe (Paris, Berlin, Rome)
  'EET-2EEST,M3.5.0/3,M10.5.0/4',     // Eastern Europe (Helsinki, Athens)
  'WET0WEST,M3.5.0/1,M10.5.0',        // Western Europe (Portugal)
  'MSK-3',                             // Moscow Time (no DST)
  
  // Asia Pacific
  'JST-9',                             // Japan Standard Time
  'KST-9',                             // Korea Standard Time  
  'CST-8',                             // China Standard Time
  'HKT-8',                             // Hong Kong Time
  'SGT-8',                             // Singapore Time
  'IST-5:30',                          // India Standard Time
  'AEST-10AEDT,M10.1.0,M4.1.0/3',     // Australia Eastern (Sydney)
  'ACST-9:30ACDT,M10.1.0,M4.1.0/3',   // Australia Central (Adelaide)
  'AWST-8',                            // Australia Western (Perth)
  'NZST-12NZDT,M9.5.0,M4.1.0/3',      // New Zealand
  
  // Middle East & Africa
  'EAT-3',                             // East Africa Time
  'CAT-2',                             // Central Africa Time  
  'WAT-1',                             // West Africa Time
  'SAST-2',                            // South Africa Time
  'GST-4',                             // Gulf Standard Time
  
  // South America
  'BRT3BRST,M10.3.0/0,M2.3.0/0',      // Brazil Time
  'ART3',                              // Argentina Time
  'CLT4CLST,M9.1.0/4,M4.1.0/3',       // Chile Time
  
  // Fixed Offsets (no DST)
  'UTC0',                              // UTC
  'GMT0',                              // Greenwich Mean Time
  'GMT-12', 'GMT-11', 'GMT-10', 'GMT-9', 'GMT-8', 'GMT-7', 'GMT-6',
  'GMT-5', 'GMT-4', 'GMT-3', 'GMT-2', 'GMT-1',
  'GMT+1', 'GMT+2', 'GMT+3', 'GMT+4', 'GMT+5', 'GMT+6', 'GMT+7', 
  'GMT+8', 'GMT+9', 'GMT+10', 'GMT+11', 'GMT+12'
]

const timezoneLabels = [
  // North America
  'US Eastern (EST/EDT)',
  'US Central (CST/CDT)', 
  'US Mountain (MST/MDT)',
  'US Pacific (PST/PDT)',
  'Alaska (AKST/AKDT)',
  'Hawaii (HST)',
  'Atlantic (AST/ADT)',
  'Newfoundland (NST/NDT)',
  
  // Europe  
  'UK - London (GMT/BST)',
  'Central Europe (CET/CEST)',
  'Eastern Europe (EET/EEST)',
  'Western Europe (WET/WEST)',
  'Moscow (MSK)',
  
  // Asia Pacific
  'Japan (JST)',
  'Korea (KST)',
  'China (CST)',
  'Hong Kong (HKT)', 
  'Singapore (SGT)',
  'India (IST)',
  'Australia Eastern (AEST/AEDT)',
  'Australia Central (ACST/ACDT)',
  'Australia Western (AWST)',
  'New Zealand (NZST/NZDT)',
  
  // Middle East & Africa
  'East Africa (EAT)',
  'Central Africa (CAT)',
  'West Africa (WAT)',
  'South Africa (SAST)',
  'Gulf States (GST)',
  
  // South America
  'Brazil (BRT/BRST)',
  'Argentina (ART)',
  'Chile (CLT/CLST)',
  
  // Fixed Offsets
  'UTC',
  'GMT',
  'GMT-12', 'GMT-11', 'GMT-10', 'GMT-9', 'GMT-8', 'GMT-7', 'GMT-6',
  'GMT-5', 'GMT-4', 'GMT-3', 'GMT-2', 'GMT-1', 
  'GMT+1', 'GMT+2', 'GMT+3', 'GMT+4', 'GMT+5', 'GMT+6', 'GMT+7',
  'GMT+8', 'GMT+9', 'GMT+10', 'GMT+11', 'GMT+12'
]

const intervals = [
  { 'name': '10s', value: 10 },
  { 'name': '30s', value: 30 },
  { 'name': '60s', value: 60 },
  { 'name': '5min', value: 300 },
  { 'name': '10min', value: 600 },
  { 'name': '30min', value: 1800 },
  { 'name': '60min', value: 3600 },
]

const states = [
  { 'name': 'ON', value: true },
  { 'name': 'OFF', value: false }
]

const tempUnits = [
  { 'name': '°C', value: false },
  { 'name': '°F', value: true }
]

const altitudeUnits = [
  { 'name': 'm', value: false },
  { 'name': 'ft', value: true }
]

const clockFormats = [
  { 'name': '24-hour', value: true },
  { 'name': '12-hour', value: false }
]

const data = ref({
  "config": {
    "rtc": {
      "sleep_interval": 60
    },
    "ntp": {
      "server_0": "pool.ntp.org",
      "server_1": "time.nist.gov",
      "tz": "GMT+8",
    },
    "buzzer": {
      "mute": true
    },
    "units": {
      "use_fahrenheit": false,
      "use_feet": false,
      "use_24_hour": true
    },
    "co2": {
      "auto_calibration": true,
      "altitude": 0
    },
    "calibration": {
      "scd40_temp_offset": 0.0,
      "sen55_temp_offset": 0.0,
      "scd40_humidity_offset": 0.0,
      "sen55_humidity_offset": 0.0
    }
  }
})

let alertTimeout
let getWifiStatusInterval
let connectTimeOut = 12000 // ms

const storeDevice = deviceStore()
const router = useRouter()
const isConnect = ref(false)
const ssid = ref('')
const password = ref('')
const showPassword = ref(false)
const ssidTip = ref(false)
const pwdTip = ref(false)
const activeItem = ref()
const isConnectFail = ref(false)
// const factoryState = ref(true)
const wifilist = ref([])
const pwdInput = ref()
const tipText = ref('')
const showDropdown = ref(false)
const intervalTip = ref(false)
const intervalTipText = ref('')
const intervalInput = ref()
const isLoading = ref(true)
const isApMode = ref(true)
const isSuccess = ref(false)
const isRecalibrating = ref(false)
const recalibrateResult = ref('')

const typePwd = computed(() => {
  return showPassword.value ? 'text' : 'password'
})

const buttonText = computed(() => {
  return isApMode.value ? 'Connect' : 'Confirm'
})

const tempUnitLabel = computed(() => data.value.config.units.use_fahrenheit ? '°F' : '°C')
const altitudeUnitLabel = computed(() => data.value.config.units.use_feet ? 'ft' : 'm')

// An offset is a difference, not a temperature: one degree of correction is
// 1.8 °F, with no freezing-point shift. Always stored in °C.
const tempOffsetField = key => computed({
  get() {
    const celsius = data.value.config.calibration[key]
    return data.value.config.units.use_fahrenheit
      ? Math.round(celsius * 9 / 5 * 100) / 100
      : celsius
  },
  set(value) {
    const entered = Number(value) || 0
    data.value.config.calibration[key] = data.value.config.units.use_fahrenheit
      ? Math.round(entered * 5 / 9 * 100) / 100
      : entered
  }
})

const scd40TempOffset = tempOffsetField('scd40_temp_offset')
const sen55TempOffset = tempOffsetField('sen55_temp_offset')

// The sensor is told metres whichever way this is entered.
const altitude = computed({
  get() {
    const metres = data.value.config.co2.altitude
    return data.value.config.units.use_feet ? Math.round(metres * 3.28084) : metres
  },
  set(value) {
    const entered = Number(value) || 0
    data.value.config.co2.altitude = data.value.config.units.use_feet
      ? Math.round(entered / 3.28084)
      : Math.round(entered)
  }
})

const recalibrateCo2 = () => {
  // The sensor has to have been breathing outdoor air for a few minutes
  // before this means anything, and it says so itself if it has not.
  isRecalibrating.value = true
  recalibrateResult.value = ''
  fetch('/api/v1/co2_recalibrate', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ target_co2: 400 })
  })
    .then(res => res.json().then(body => ({ ok: res.status === 200, body })))
    .then(({ ok, body }) => {
      recalibrateResult.value = ok
        ? `Recalibrated to ${body.target_co2} ppm (baseline moved ${body.correction} ppm)`
        : (body.error || 'Recalibration failed')
    })
    .catch(err => {
      console.log('Recalibration failed:', err)
      recalibrateResult.value = 'Recalibration failed'
    })
    .finally(() => {
      isRecalibrating.value = false
    })
}

onMounted(() => {
  checkDeviceMode()
  getWlan()
  loadCurrentConfig()
  console.log(connectTimeOut)
})

const checkDeviceMode = () => {
  fetch('/api/v1/wifi_status')
    .then(res => {
      if (res.status === 200) {
        return res.json()
      } else {
        throw new Error()
      }
    })
    .then(res => {
      // If device has an IP and is connected, it's not in AP mode
      isApMode.value = !res.status || !res.ip
    })
    .catch(err => {
      console.log('Could not determine device mode:', err)
      isApMode.value = true
    })
}

const loadCurrentConfig = () => {
  fetch('/api/v1/config')
    .then(res => {
      if (res.status === 200) {
        return res.json()
      } else {
        throw new Error()
      }
    })
    .then(res => {
      // Merge rather than replace: /api/v1/config streams the device's
      // db.json as it is on disk, and a device whose filesystem image
      // predates a setting simply has no key for it. Replacing wholesale
      // would leave the form bound to undefined.
      data.value.config = { ...data.value.config, ...res.config }
      
      // Also populate individual form fields
      if (res.config.wifi) {
        ssid.value = res.config.wifi.ssid || ''
        password.value = res.config.wifi.password || ''
      }
      
      console.log('Loaded current config:', res.config)
      isLoading.value = false
    })
    .catch(err => {
      console.log('Failed to load config:', err)
      isLoading.value = false
    })
}

const itemActive = i => {
  const isActive = activeItem.value === i
  return {
    'bg-indigo-600': isActive,
    'text-white': isActive,
    'text-black': !isActive,
    'bg-slate-100': !isActive
  }
}

const getWlan = () => {
  fetch('/api/v1/wifi_list')
    .then(res => {
      if (res.status === 200) {
        return res.json()
      } else {
        throw new Error()
      }
    })
    .then(res => {
      wifilist.value = res.ap_list
    })
    .catch(err => {
      console.log(err)
    })
}

const checkSSIDInput = () => {
  if (ssid.value.trim() === '') {
    ssidTip.value = true
  } else {
    ssidTip.value = false
  }
}

const checkPWDInput = () => {
  if (password.value.trim() === '') {
    pwdTip.value = true
  } else {
    pwdTip.value = false
  }
}

const handleConnect = () => {
  if (ssid.value.trim() === '' || password.value.trim() === '') {
    checkPWDInput()
    checkSSIDInput()
    return
  }

  isConnect.value = true

  handlePostConfig()

  if (isApMode.value) {
    // In AP mode, try to connect to WiFi
    fetch('/api/v1/wifi_connect', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({
        "wifi": {
          "ssid": ssid.value,
          "password": password.value
        }
      })
    })
      .then(res => {
        if (res.status === 200 || res.status === 201) {
          return res.json()
        } else {
          throw new Error()
        }
      })
      .then(res => {
        clearInterval(getWifiStatusInterval)
        getWifiStatusInterval = setInterval(() => {
          if (connectTimeOut === 0) {
            connectTimeOut = 12000
            clearInterval(getWifiStatusInterval)
            tipText.value = 'Connect fail.'
            isConnectFail.value = true
            clearTimeout(alertTimeout)
            alertTimeout = setTimeout(() => isConnectFail.value = false, 1500)
            isConnect.value = false
          } else {
            connectTimeOut -= 500
            getWifiStatus()
          }
        }, 500)
      })
      .catch(err => {
        tipText.value = 'Connect fail.'
        isConnectFail.value = true
        clearTimeout(alertTimeout)
        alertTimeout = setTimeout(() => isConnectFail.value = false, 1500)
        console.log(err)
        isConnect.value = false
      })
  } else {
    // In connected mode, just save settings and show confirmation
    setTimeout(() => {
      tipText.value = 'Settings saved successfully!'
      isSuccess.value = true
      clearTimeout(alertTimeout)
      alertTimeout = setTimeout(() => isSuccess.value = false, 2000)
      isConnect.value = false
    }, 500)
  }
}

const getWifiStatus = () => {
  fetch('/api/v1/wifi_status')
    .then(res => {
      if (res.status === 200) {
        return res.json()
      } else {
        throw new Error()
      }
    })
    .then(res => {
      if (res.psk_status) {
        if (res.status) {
          clearInterval(getWifiStatusInterval)
          storeDevice.mac = res.mac.replaceAll(':', '')
          router.push({ name: 'deviceInfo' })
        }
      } else {
        tipText.value = 'Incorrect password.'
        isConnectFail.value = true
        clearTimeout(alertTimeout)
        alertTimeout = setTimeout(() => isConnectFail.value = false, 1500)
        clearInterval(getWifiStatusInterval)
        isConnect.value = false
      }
    })
    .catch(err => {
      tipText.value = 'Connect fail.'
      isConnectFail.value = true
      clearTimeout(alertTimeout)
      alertTimeout = setTimeout(() => isConnectFail.value = false, 1500)
      clearInterval(getWifiStatusInterval)
      isConnect.value = false
      console.log(err)
    })
}

const handlePostConfig = () => {
  let d = JSON.parse(JSON.stringify(data.value))
  fetch('/api/v1/config', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
    },
    body: JSON.stringify(d)
  })
    .then(res => {
      if (res.status === 201 || res.status === 200) {
        return res.json()
      } else {
        throw new Error()
      }
    })
    .then(res => {
      return res
    })
    .catch(err => {
      console.log(err)
    })
}

const handleSelectWifi = (wifi, index) => {
  ssid.value = wifi
  activeItem.value = index
  pwdInput.value.focus()
  ssidTip.value = false
}

const handleIntervalInput = (e) => {
  const isNumber = /^\d+$/g.test(e.target.value)
  if (!isNumber) {
    intervalTipText.value = 'please enter number'
    intervalTip.value = true
  } else if (Number(e.target.value) > 86400) {
    intervalTipText.value = 'is over than 84600s (24h)'
    intervalTip.value = true
  } else {
    intervalTip.value = false
  }

  data.value.config.rtc.sleep_interval = Number(e.target.value)
}

const closeDropdown = (event) => {
  if (!intervalInput.value.contains(event.target)) {
    showDropdown.value = false;
    document.removeEventListener('click', closeDropdown);
  }
}

const selectItem = (value) => {
  data.value.config.rtc.sleep_interval = value;
  showDropdown.value = false;
  intervalTip.value = false
}

const handleToggleDropdown = () => {
  showDropdown.value = !showDropdown.value
  if (showDropdown.value) {
    document.addEventListener('click', closeDropdown);
  } else {
    document.removeEventListener('click', closeDropdown);
  }
}

</script>

<template>
  <div v-if="isLoading" class="flex min-h-screen flex-col justify-center items-center px-6 lg:px-8 bg-white">
    <div class="text-center">
      <span class="loading loading-spinner loading-lg"></span>
      <p class="mt-4 text-gray-600">Loading settings...</p>
    </div>
  </div>
  <div v-else class="flex min-h-screen flex-col justify-center items-center sm:justify-start px-6 lg:px-8 bg-white">
    <div class="w-full py-4 sm:max-w-sm">
      <h2 class="text-center text-4xl font-semibold leading-9 tracking-tight text-gray-900">
        AirQ WiFi Setup
      </h2>
    </div>

    <div class="flex-grow w-full">
      <div class="w-full mx-auto mb-2 sm:max-w-sm rounded-md border-slate-300">
        <h2 class="text-xl p-3 rounded-t-md bg-slate-300">WiFi</h2>
        <ul v-if="wifilist.length">
          <li
            class="cursor-pointer p-3 border-b border-b-slate-300 hover:bg-indigo-600 hover:text-white text-md last:rounded-b-md last:border-none"
            v-for="(item, i) in wifilist" :class="itemActive(i)" @click="handleSelectWifi(item, i)">
            {{ item }}
          </li>
        </ul>
        <div v-else class="p-3 bg-slate-100 text-md rounded-b-md">
          None
        </div>
      </div>

      <div class="w-full mx-auto sm:max-w-sm mb-4">
        <form class="space-y-4 p-3 bg-slate-100 rounded-md">
          <div class="">
            <label for="ssid" class="block text-md text-gray-900">
              WiFi
            </label>
            <div class="mt-2">
              <input id="ssid" type="text"
                class="block w-full rounded-md border border-gray-600 py-1.5 px-2 text-gray-900 shadow-sm sm:text-sm sm:leading-6"
                v-model="ssid" @blur="checkSSIDInput">
              <p v-show="ssidTip" class="text-red-500 text-sm">Please enter the WiFi</p>
            </div>
          </div>
          <div>
            <div class="flex items-center justify-between">
              <label for="password" class="block text-md text-gray-900">
                Password
              </label>
            </div>
            <div class="mt-2">
              <input ref="pwdInput" id="password" :type="typePwd"
                class="block w-full rounded-md border border-gray-600 py-1.5 px-2 text-gray-900 shadow-sm sm:text-sm sm:leading-6"
                v-model="password" @blur="checkPWDInput">
              <p v-show="pwdTip" class="text-red-500 text-sm">Please enter the password.</p>
              <div class="mt-2 flex items-center">
                <input type="checkbox" id="showpwd" class="checkbox checkbox-xs mr-2" v-model="showPassword" />
                <label for="showpwd" class="text-sm text-gray-900">Show Password</label>
              </div>
            </div>
          </div>
        </form>
      </div>

      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          Power Config
        </div>
        <div class="p-4 text-gray-600">
          <div class="my-2" ref="intervalInput">
            <label for="" class="inline-block w-[198px] ">Update Interval (s)</label>
            <div class="relative w-42 h-[34px]">
              <input class="border rounded p-1 w-full" @input="e => handleIntervalInput(e)"
                :value="data.config.rtc.sleep_interval" />
              <i class="interval-input" @click="handleToggleDropdown"></i>
              <p v-show="intervalTip" class="text-red-500 text-sm pl-2">{{ intervalTipText }}</p>
              <ul v-if="showDropdown" class="absolute top-[30px] w-full rounded-t-md border bg-white cursor-pointer ">
                <li class="hover:bg-slate-100 p-2" v-for="item in intervals" :key="item.name"
                  @click="selectItem(item.value)">
                  {{ item.name }}
                </li>
              </ul>
            </div>
          </div>
        </div>
      </div>
      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          NTP Config
        </div>
        <div class="p-4 text-gray-600">
          <div>
            <label for="server_0" class="inline-block w-48 mr-2">Server 0</label>
            <input type="text" id="server_0" class="border rounded p-1 w-full" v-model="data.config.ntp.server_0">
          </div>
          <div class="my-2">
            <label for="" class="inline-block w-48 mr-2">Server 1</label>
            <input type="text" class="border rounded p-1 w-full" v-model="data.config.ntp.server_1">
          </div>
          <div class="my-2">
            <label for="time_zone" class="inline-block w-48 mr-2">Time Zone</label>
            <select id="time_zone" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.ntp.tz">
              <option v-for="(timezone, index) in timezones" :key="index" :value="timezone">
                {{ timezoneLabels[index] }}
              </option>
            </select>
          </div>
        </div>
      </div>
      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          Buzzer Config
        </div>
        <div class="p-4 text-gray-600">
          <div class="my-2">
            <label for="buzzer" class="inline-block w-48 mr-2">State</label>
            <select id="buzzer" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.buzzer.mute">
              <option v-for="state in states" :value="state.value">
                {{ state.name }}
              </option>
            </select>
          </div>
        </div>
      </div>

      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          Units
        </div>
        <div class="p-4 text-gray-600">
          <div class="my-2">
            <label for="tempunit" class="inline-block w-48 mr-2">Temperature</label>
            <select id="tempunit" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.units.use_fahrenheit">
              <option v-for="unit in tempUnits" :value="unit.value">
                {{ unit.name }}
              </option>
            </select>
          </div>
          <div class="my-2">
            <label for="altitudeunit" class="inline-block w-48 mr-2">Altitude</label>
            <select id="altitudeunit" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.units.use_feet">
              <option v-for="unit in altitudeUnits" :value="unit.value">
                {{ unit.name }}
              </option>
            </select>
          </div>
          <div class="my-2">
            <label for="clockformat" class="inline-block w-48 mr-2">Clock</label>
            <select id="clockformat" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.units.use_24_hour">
              <option v-for="format in clockFormats" :value="format.value">
                {{ format.name }}
              </option>
            </select>
          </div>
        </div>
      </div>

      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          Sensor Calibration
        </div>
        <div class="p-4 text-gray-600">
          <div class="my-2">
            <label for="scd40temp" class="inline-block w-48 mr-2">SCD40 Temp Offset ({{ tempUnitLabel }})</label>
            <input type="number" step="0.1" id="scd40temp" class="border rounded p-1 w-full" 
                   v-model.number="scd40TempOffset">
          </div>
          <div class="my-2">
            <label for="sen55temp" class="inline-block w-48 mr-2">SEN55 Temp Offset ({{ tempUnitLabel }})</label>
            <input type="number" step="0.1" id="sen55temp" class="border rounded p-1 w-full" 
                   v-model.number="sen55TempOffset">
          </div>
          <div class="my-2">
            <label for="scd40humidity" class="inline-block w-48 mr-2">SCD40 Humidity Offset (%)</label>
            <input type="number" step="0.1" id="scd40humidity" class="border rounded p-1 w-full" 
                   v-model.number="data.config.calibration.scd40_humidity_offset">
          </div>
          <div class="my-2">
            <label for="sen55humidity" class="inline-block w-48 mr-2">SEN55 Humidity Offset (%)</label>
            <input type="number" step="0.1" id="sen55humidity" class="border rounded p-1 w-full" 
                   v-model.number="data.config.calibration.sen55_humidity_offset">
          </div>
        </div>
      </div>

      <div class="rounded-lg mx-auto sm:max-w-sm bg-slate-100 my-4">
        <div class="bg-slate-300 rounded-t-lg p-3 sm:px-6 text-xl sm:font-semibold text-gray-600">
          CO2
        </div>
        <div class="p-4 text-gray-600">
          <div class="my-2">
            <label for="asc" class="inline-block w-48 mr-2">Self-Calibration</label>
            <select id="asc" class="select border bg-white rounded p-1 h-8 w-full" v-model="data.config.co2.auto_calibration">
              <option v-for="state in states" :value="state.value">
                {{ state.name }}
              </option>
            </select>
            <p class="text-xs mt-1">
              Assumes the sensor sees outdoor air regularly. Turn it off if the device never leaves the room.
            </p>
          </div>
          <div class="my-2">
            <label for="altitude" class="inline-block w-48 mr-2">Altitude ({{ altitudeUnitLabel }})</label>
            <input type="number" step="1" min="0" id="altitude" class="border rounded p-1 w-full"
                   v-model.number="altitude">
          </div>
          <div class="my-2">
            <button class="rounded bg-slate-300 w-full p-2 disabled:opacity-50"
                    :disabled="isRecalibrating" @click="recalibrateCo2">
              {{ isRecalibrating ? 'Recalibrating...' : 'Recalibrate to 400 ppm' }}
            </button>
            <p class="text-xs mt-1">
              Leave the device in outdoor air for at least 3 minutes first, then press this.
            </p>
            <p v-if="recalibrateResult" class="text-xs mt-1 font-semibold">{{ recalibrateResult }}</p>
          </div>
        </div>
      </div>

      <div class="w-full mx-auto sm:max-w-sm mb-4">
        <button class="w-full btn rounded-full text-sm font-semibold leading-6 shadow-sm" :disabled="isConnect"
          @click.prevent="handleConnect">
          <span v-show="isConnect" class="loading loading-spinner"></span>
          {{ buttonText }}
        </button>
      </div>
    </div>
    <div class="py-2 text-center text-gray-600 text-sm">
      Copyright &copy;2023 M5Stack
    </div>

        <TipComponent :text="tipText" type="error" :display="isConnectFail" />
    <TipComponent :text="tipText" type="success" :display="isSuccess" />
  </div>
</template>

<style scoped>
.input-group {
  position: relative;
}

.interval-input {
  width: 34px;
  height: 34px;
  display: block;
  position: absolute;
  right: 0px;
  top: 0px;
  cursor: pointer;
  background-image: linear-gradient(45deg, transparent 50%, currentColor 50%), linear-gradient(135deg, currentColor 50%, transparent 50%);
  background-position: calc(100% - 20px) calc(1px + 50%), calc(100% - 16.1px) calc(1px + 50%);
  background-size: 4px 4px, 4px 4px;
  background-repeat: no-repeat;
}

.dropdown {
  position: absolute;
  top: 30px;
  border-radius: 2px;
  background-color: #fff;
  list-style-type: none;
  padding: 0;
  border: 1px solid #ccc;
  z-index: 99;
}

.dropdown li {
  padding: 5px 10px;
  cursor: pointer;
}

.dropdown li:hover {
  background-color: rgb(37 99 235 / var(--tw-bg-opacity));
}

.dropdown li:hover {
  background-color: #f0f0f0;
}
</style>