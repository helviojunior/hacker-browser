// Proxy Switch — UI do popup. Lê/escreve o estado em storage.local; o
// background.js observa as mudanças e aplica o chrome.proxy.

const DEFAULT_STATE = {
  enabled: true,
  activeId: 'burp',
  proxies: [
    {id: 'burp', name: 'Burp', scheme: 'http', host: '127.0.0.1', port: 8080},
  ],
};

async function getState() {
  const o = await chrome.storage.local.get('proxyState');
  return o.proxyState || structuredClone(DEFAULT_STATE);
}

async function setState(state) {
  await chrome.storage.local.set({proxyState: state});
}

function uid() {
  return 'p' + Date.now().toString(36) + Math.random().toString(36).slice(2, 6);
}

function render(state) {
  document.getElementById('enabled').checked = !!state.enabled;
  const list = document.getElementById('list');
  list.classList.toggle('disabled', !state.enabled);
  list.textContent = '';
  for (const p of state.proxies) {
    const li = document.createElement('li');

    const radio = document.createElement('input');
    radio.type = 'radio';
    radio.name = 'active';
    radio.checked = p.id === state.activeId;
    radio.addEventListener('change', async () => {
      const s = await getState();
      s.activeId = p.id;
      await setState(s);
      render(s);
    });

    const meta = document.createElement('div');
    meta.className = 'meta';
    const name = document.createElement('div');
    name.className = 'name';
    name.textContent = p.name;
    const addr = document.createElement('div');
    addr.className = 'addr';
    addr.textContent = `${p.scheme}://${p.host}:${p.port}`;
    meta.append(name, addr);

    const del = document.createElement('button');
    del.className = 'del';
    del.type = 'button';
    del.textContent = '✕';
    del.title = 'Remover';
    del.addEventListener('click', async () => {
      const s = await getState();
      s.proxies = s.proxies.filter(x => x.id !== p.id);
      if (s.activeId === p.id) {
        s.activeId = s.proxies.length ? s.proxies[0].id : null;
      }
      await setState(s);
      render(s);
    });

    li.append(radio, meta, del);
    list.append(li);
  }
}

document.getElementById('enabled').addEventListener('change', async (e) => {
  const s = await getState();
  s.enabled = e.target.checked;
  await setState(s);
  render(s);
});

document.getElementById('addForm').addEventListener('submit', async (e) => {
  e.preventDefault();
  const name = document.getElementById('name').value.trim();
  const scheme = document.getElementById('scheme').value;
  const host = document.getElementById('host').value.trim();
  const port = parseInt(document.getElementById('port').value, 10);
  if (!name || !host || !port) {
    return;
  }
  const s = await getState();
  const id = uid();
  s.proxies.push({id, name, scheme, host, port});
  s.activeId = id;  // já seleciona o novo
  await setState(s);
  e.target.reset();
  render(s);
});

getState().then(render);
