const { app, BrowserWindow, ipcMain, Menu, shell } = require('electron');
const http = require('http');
const fs = require('fs');
const path = require('path');

const APP_ROOT = path.resolve(__dirname, '..');
const MIME_TYPES = {
  '.html': 'text/html; charset=utf-8',
  '.css':  'text/css; charset=utf-8',
  '.js':   'application/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png':  'image/png',
  '.jpg':  'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.svg':  'image/svg+xml',
  '.ico':  'image/x-icon',
};

let mainWindow = null;
let localServer = null;
let pendingSerialCallback = null;
let currentSerialPorts = [];

// Enforce single instance
const gotLock = app.requestSingleInstanceLock();
if (!gotLock) {
  app.quit();
} else {
  app.on('second-instance', () => {
    if (mainWindow) {
      if (mainWindow.isMinimized()) mainWindow.restore();
      mainWindow.focus();
    }
  });
}

function startLocalServer(preferredPort = 18080) {
  return new Promise((resolve, reject) => {
    const server = http.createServer((req, res) => {
      try {
        const cleanUrl = (req.url || '/').split('?')[0];
        let relPath = decodeURIComponent(cleanUrl.replace(/^\/+/, ''));
        if (!relPath) relPath = 'index.html';

        const fullPath = path.resolve(APP_ROOT, relPath);
        if (!fullPath.startsWith(APP_ROOT) || !fs.existsSync(fullPath) || fs.statSync(fullPath).isDirectory()) {
          res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
          res.end('404 Not Found');
          return;
        }

        const ext = path.extname(fullPath).toLowerCase();
        const contentType = MIME_TYPES[ext] || 'application/octet-stream';
        const data = fs.readFileSync(fullPath);
        res.writeHead(200, {
          'Content-Type': contentType,
          'Cache-Control': 'no-cache',
        });
        res.end(data);
      } catch (err) {
        res.writeHead(500, { 'Content-Type': 'text/plain; charset=utf-8' });
        res.end('Internal Error: ' + err.message);
      }
    });

    server.on('error', (err) => {
      if (err.code === 'EADDRINUSE' && preferredPort !== 0) {
        server.listen(0, '127.0.0.1');
      } else {
        reject(err);
      }
    });

    server.on('listening', () => {
      const addr = server.address();
      resolve({ server, port: addr.port });
    });

    server.listen(preferredPort, '127.0.0.1');
  });
}

function formatPortInfo(port) {
  return {
    portId: port.portId,
    portName: port.portName || port.portId,
    displayName: port.displayName || 'Thiết bị USB Serial',
    vendorId: port.vendorId || '',
    productId: port.productId || '',
  };
}

function setupSerialHandlers(win) {
  const ses = win.webContents.session;

  ses.setPermissionCheckHandler((webContents, permission) => {
    if (permission === 'serial') return true;
    return false;
  });

  ses.setDevicePermissionHandler((details) => {
    if (details.deviceType === 'serial') return true;
    return false;
  });

  ses.on('serial-port-added', (event, port) => {
    if (!currentSerialPorts.some((p) => p.portId === port.portId)) {
      currentSerialPorts.push(formatPortInfo(port));
      if (pendingSerialCallback && mainWindow && !mainWindow.isDestroyed()) {
        mainWindow.webContents.send('serial:ports-updated', currentSerialPorts);
      }
    }
  });

  ses.on('serial-port-removed', (event, port) => {
    currentSerialPorts = currentSerialPorts.filter((p) => p.portId !== port.portId);
    if (pendingSerialCallback && mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.send('serial:ports-updated', currentSerialPorts);
    }
  });

  ses.on('select-serial-port', (event, portList, webContents, callback) => {
    event.preventDefault();

    // Cancel any previous pending picker cleanly
    if (pendingSerialCallback) {
      try { pendingSerialCallback(''); } catch {}
      pendingSerialCallback = null;
    }

    pendingSerialCallback = callback;
    currentSerialPorts = (portList || []).map(formatPortInfo);

    if (mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.send('serial:picker-open', currentSerialPorts);
    } else {
      pendingSerialCallback = null;
      callback('');
    }
  });
}

ipcMain.on('serial:select', (event, portId) => {
  if (pendingSerialCallback) {
    const cb = pendingSerialCallback;
    pendingSerialCallback = null;
    cb(portId || '');
  }
});

async function createMainWindow() {
  const { server, port } = await startLocalServer(18080);
  localServer = server;

  Menu.setApplicationMenu(null);

  mainWindow = new BrowserWindow({
    width: 1380,
    height: 840,
    minWidth: 960,
    minHeight: 620,
    title: 'AirGuard — Giám Sát Môi Trường STM32 & ESP32',
    icon: path.join(APP_ROOT, 'assets', 'icon.ico'),
    backgroundColor: '#090e1a',
    autoHideMenuBar: true,
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  setupSerialHandlers(mainWindow);

  // Useful keyboard shortcuts (F11 fullscreen, F12 DevTools, Ctrl+R reload)
  mainWindow.webContents.on('before-input-event', (event, input) => {
    if (input.type === 'keyDown') {
      if (input.key === 'F12') {
        mainWindow.webContents.toggleDevTools();
      } else if (input.key === 'F11') {
        mainWindow.setFullScreen(!mainWindow.isFullScreen());
      } else if (input.control && input.key.toLowerCase() === 'r') {
        mainWindow.webContents.reload();
      }
    }
  });

  // Open external links in default OS browser
  mainWindow.webContents.setWindowOpenHandler(({ url }) => {
    shell.openExternal(url);
    return { action: 'deny' };
  });

  mainWindow.once('ready-to-show', () => {
    mainWindow.show();
  });

  mainWindow.on('closed', () => {
    if (pendingSerialCallback) {
      try { pendingSerialCallback(''); } catch {}
      pendingSerialCallback = null;
    }
    mainWindow = null;
  });

  await mainWindow.loadURL(`http://127.0.0.1:${port}/`);
}

app.whenReady().then(createMainWindow).catch((err) => {
  console.error('Failed to launch AirGuard Monitor:', err);
  app.quit();
});

app.on('window-all-closed', () => {
  if (localServer) {
    try { localServer.close(); } catch {}
    localServer = null;
  }
  app.quit();
});
