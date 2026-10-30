// Proxy Switch (Hacker Browser) — service worker.
// Mantém o estado (proxies + ativo + liga/desliga) em storage.local e aplica
// a configuração via chrome.proxy. Reaplica em install/startup e a cada mudança.

const DEFAULT_STATE = {
  enabled: true,
  activeId: 'burp',
  proxies: [
    {id: 'burp', name: 'Burp', scheme: 'http', host: '127.0.0.1', port: 8080},
  ],
};

async function getState() {
  const o = await chrome.storage.local.get('proxyState');
  return o.proxyState || null;
}

async function setState(state) {
  await chrome.storage.local.set({proxyState: state});
}

function buildConfig(proxy) {
  return {
    mode: 'fixed_servers',
    rules: {
      singleProxy: {
        scheme: proxy.scheme,
        host: proxy.host,
        port: Number(proxy.port),
      },
      // Não passa localhost pelo proxy (evita laço com o próprio Burp local).
      bypassList: ['<local>'],
    },
  };
}

function activeProxy(state) {
  return state.proxies.find(p => p.id === state.activeId) || null;
}

async function apply(state) {
  const active = activeProxy(state);
  if (state.enabled && active) {
    await chrome.proxy.settings.set(
        {value: buildConfig(active), scope: 'regular'});
  } else {
    // Volta ao proxy do sistema (sem interceptação).
    await chrome.proxy.settings.set({value: {mode: 'system'}, scope: 'regular'});
  }
  updateBadge(state);
}

function updateBadge(state) {
  const on = state.enabled && !!activeProxy(state);
  chrome.action.setBadgeText({text: on ? 'ON' : ''});
  chrome.action.setBadgeBackgroundColor({color: on ? '#E2242F' : '#777777'});
  chrome.action.setTitle({
    title: on ? `Proxy: ${activeProxy(state).name} (ligado)` : 'Proxy: desligado',
  });
}

async function ensureInit() {
  let state = await getState();
  if (!state) {
    state = structuredClone(DEFAULT_STATE);
    await setState(state);
  }
  await apply(state);
}

chrome.runtime.onInstalled.addListener(ensureInit);
chrome.runtime.onStartup.addListener(ensureInit);

chrome.storage.onChanged.addListener((changes, area) => {
  if (area === 'local' && changes.proxyState && changes.proxyState.newValue) {
    apply(changes.proxyState.newValue);
  }
});

// Também aplica quando o service worker é (re)carregado.
ensureInit();
