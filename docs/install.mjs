import { ESPLoader, Transport } from './vendor/esptool-js-0.7.1/bundle.mjs';

const APP_ADDRESS = 0x10000;
const APP_MAX_SIZE = 0x177000;
const PARTITION_ADDRESS = 0x8000;
const PARTITION_LENGTH = 0xc00;
const PARTITION_MD5 = '0df2c2c6687bac883c725683085a576b';
const FIRMWARE_ORIGIN = 'https://dev.kubaandrysek.cz';

const byId = (id) => document.getElementById(id);
const file = byId('firmware');
const flash = byId('flash');
const check = byId('check');
const monitor = byId('monitor');
const stop = byId('stop');
const log = byId('log');
const status = byId('status');
const progress = byId('progress');
const supported = window.isSecureContext && Boolean(navigator.serial);
let busy = false;
let reader;
let previousPort;
let remoteUrl;
let sourceError;

const binary = new URLSearchParams(location.search).get('binary');
if (binary !== null) {
  try {
    const url = new URL(binary.startsWith('dev.kubaandrysek.cz/') ? 'https://' + binary : binary);
    if (
      url.origin !== FIRMWARE_ORIGIN ||
      url.username ||
      url.password ||
      url.hash ||
      !url.pathname.toLowerCase().endsWith('.bin')
    )
      throw new Error();
    remoteUrl = url;
    byId('download').href = url.href;
    byId('remote-source').hidden = false;
  } catch {
    sourceError =
      'Odkaz musí vést na HTTPS soubor .bin na dev.kubaandrysek.cz. Soubor můžeš také vybrat ručně.';
  }
}

function append(text) {
  log.textContent = (log.textContent + text).slice(-60000);
  log.scrollTop = log.scrollHeight;
}

function controls() {
  const sourceSelected = file.files.length > 0 || Boolean(remoteUrl);
  flash.disabled = !supported || busy || !sourceSelected;
  check.disabled = !window.isSecureContext || busy || !sourceSelected;
  monitor.disabled = !supported || busy;
  stop.disabled = !reader;
  file.disabled = busy;
}

async function sha256(bytes) {
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
  return Array.from(digest, (byte) => byte.toString(16).padStart(2, '0')).join('');
}

async function validateUpdate(bytes) {
  if (bytes.length < 288 || bytes.length > APP_MAX_SIZE)
    throw new Error('Velikost souboru neodpovídá aktualizaci Betlému.');
  const header = new DataView(bytes.buffer);
  const project = new TextDecoder().decode(bytes.subarray(80, 112)).split('\0')[0];
  if (
    bytes[0] !== 0xe9 ||
    header.getUint16(12, true) !== 9 ||
    header.getUint32(32, true) !== 0xabcd5432 ||
    project !== 'lego_betlem'
  )
    throw new Error('Vyber samostatný soubor aplikace LEGO Betlém pro ESP32‑S3.');
  if (new TextDecoder().decode(bytes).includes('wokwi-test-only\0'))
    throw new Error('Vybraný soubor je simulační firmware pro Wokwi.');
  if (
    bytes[23] !== 1 ||
    (await sha256(bytes.subarray(0, -32))) !==
      Array.from(bytes.subarray(-32), (byte) => byte.toString(16).padStart(2, '0')).join('')
  )
    throw new Error('Soubor nemá platný kontrolní součet obrazu ESP-IDF.');
  return bytes;
}

async function readUpdate(selected) {
  if (selected) {
    if (selected.size > APP_MAX_SIZE) throw new Error('Velikost souboru neodpovídá aktualizaci Betlému.');
    return validateUpdate(new Uint8Array(await selected.arrayBuffer()));
  }
  status.textContent = 'Stahuji firmware…';
  let response;
  try {
    response = await fetch(remoteUrl, {
      mode: 'cors',
      credentials: 'omit',
      cache: 'no-store',
      redirect: 'error',
      signal: AbortSignal.timeout(30000),
    });
  } catch {
    throw new Error(
      'Firmware nelze stáhnout. Ověř dostupnost souboru a CORS nebo ho stáhni přímo a vyber ručně.',
    );
  }
  if (!response.ok) throw new Error('Hosting vrátil HTTP ' + response.status + '. Ověř odkaz na firmware.');
  if (!response.body) throw new Error('Hosting vrátil prázdnou odpověď.');
  const stream = response.body.getReader();
  const buffer = new Uint8Array(APP_MAX_SIZE);
  let size = 0;
  try {
    for (;;) {
      const { done, value } = await stream.read();
      if (done) break;
      if (value.length > buffer.length - size) {
        await stream.cancel();
        throw new Error('Stažený soubor přesahuje velikost oddílu aplikace.');
      }
      buffer.set(value, size);
      size += value.length;
    }
  } finally {
    stream.releaseLock();
  }
  return validateUpdate(buffer.slice(0, size));
}

check.addEventListener('click', async () => {
  busy = true;
  controls();
  progress.value = 0;
  const selected = file.files[0];
  try {
    const update = await readUpdate(selected);
    const digest = await sha256(update);
    status.textContent = 'Soubor Betléma pro ESP32‑S3 je v pořádku. USB nebylo potřeba.';
    append(
      '\nOvěření souboru: ' +
        (selected ? 'lokální soubor' : 'stažení z hostingu, HTTP a CORS v pořádku') +
        '\nVelikost: ' + update.length + ' B\nSHA-256: ' + digest + '\n',
    );
  } catch (error) {
    status.textContent = error.message;
    append(status.textContent + '\n');
  } finally {
    busy = false;
    controls();
  }
});

flash.addEventListener('click', async () => {
  busy = true;
  controls();
  progress.value = 0;
  let transport;
  let loader;
  let bootloaderReady = false;
  let writeStarted = false;
  try {
    // Request the port while this click still grants browser user activation.
    const port = await navigator.serial.requestPort();
    const update = await readUpdate(file.files[0]);
    previousPort = port;
    transport = new Transport(port);
    loader = new ESPLoader({
      transport,
      baudrate: 115200,
      terminal: {
        clean: () => {
          log.textContent = '';
        },
        write: append,
        writeLine: (s) => append(s + '\n'),
      },
    });
    status.textContent = 'Ověřuji zařízení a oddíly…';
    await loader.main();
    bootloaderReady = true;
    if (loader.chip.CHIP_NAME !== 'ESP32-S3' || !loader.IS_STUB)
      throw new Error('Tento postup vyžaduje ESP32‑S3 s funkčním nahrávacím režimem.');
    if ((await loader.detectFlashSize()) !== '8MB') throw new Error('Očekávám řadič Betlému s 8 MB flash.');
    if ((await loader.flashMd5sum(PARTITION_ADDRESS, PARTITION_LENGTH)) !== PARTITION_MD5)
      throw new Error('Rozložení flash neodpovídá stávajícímu řadiči Betlému.');

    status.textContent = 'Zapisuji aktualizaci…';
    writeStarted = true;
    await loader.writeFlash({
      fileArray: [{ data: update, address: APP_ADDRESS }],
      eraseAll: false,
      compress: true,
      flashMode: 'keep',
      flashFreq: 'keep',
      flashSize: 'keep',
      calculateMD5Hash: (bytes) => window.md5(bytes),
      reportProgress: (_file, done, total) => {
        if (total) progress.value = (100 * done) / total;
      },
    });
    status.textContent = 'Zápis ověřen. Restartuji zařízení…';
    await loader.after('hard_reset');
    progress.value = 100;
    status.textContent = 'Firmware byl zapsán a zařízení restartováno.';
  } catch (error) {
    status.textContent = error.name === 'NotFoundError' ? 'Výběr portu byl zrušen.' : error.message;
    append(status.textContent + '\n');
  } finally {
    if (transport) {
      if (bootloaderReady && !writeStarted) {
        try {
          await loader.after('hard_reset');
        } catch {
          append('Pro návrat do provozu stiskni EN/RESET.\n');
        }
      }
      try {
        await transport.disconnect();
      } catch {
        append('Port se nepodařilo zavřít. Odpoj a znovu připoj USB.\n');
      }
    }
    busy = false;
    controls();
  }
});

monitor.addEventListener('click', async () => {
  busy = true;
  controls();
  let port;
  let opened = false;
  try {
    port = previousPort || (await navigator.serial.requestPort());
    await port.open({ baudRate: 115200 });
    opened = true;
    previousPort = port;
    reader = port.readable.getReader();
    controls();
    const decoder = new TextDecoder();
    append('\nKonzole připojena.\n');
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      append(decoder.decode(value, { stream: true }));
    }
    append(decoder.decode());
  } catch (error) {
    previousPort = undefined;
    append(error.message + '\n');
  } finally {
    reader?.releaseLock();
    reader = undefined;
    if (opened) {
      try {
        await port.close();
      } catch {
        append('USB port byl odpojen nebo jej nelze zavřít.\n');
      }
    }
    busy = false;
    controls();
  }
});

stop.addEventListener('click', () => reader?.cancel().catch((error) => append(error.message + '\n')));
byId('clear').addEventListener('click', () => {
  log.textContent = '';
});
file.addEventListener('change', controls);
if (!supported)
  status.textContent = 'Otevři stránku přes HTTPS v desktopovém Chromu nebo Edge s podporou Web Serial.';
else if (sourceError) status.textContent = sourceError;
else if (remoteUrl) status.textContent = 'Připoj ESP32‑S3 a spusť stažení a nahrání.';
controls();
