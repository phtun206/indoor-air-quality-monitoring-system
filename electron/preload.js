const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('airguardDesktop', {
  isDesktopApp: true,
  onSerialPickerOpen: (handler) => {
    ipcRenderer.on('serial:picker-open', (_event, ports) => handler(ports));
  },
  onSerialPortsUpdated: (handler) => {
    ipcRenderer.on('serial:ports-updated', (_event, ports) => handler(ports));
  },
  selectSerialPort: (portId) => {
    ipcRenderer.send('serial:select', portId || '');
  },
});
