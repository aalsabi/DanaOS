// Optional main-process adapter for an Electron app that owns its native Menu.
// Call attach() once after app.whenReady(). No renderer or preload access.
'use strict';
const { app, BrowserWindow, Menu } = require('electron');
const net = require('node:net');
const path = require('node:path');

exports.attach = function attach() {
    const { XDG_RUNTIME_DIR: runtime, WAYLAND_DISPLAY: display, XDG_CURRENT_DESKTOP: desktop } = process.env;
    if (desktop !== 'DanaOS' || !runtime || !path.isAbsolute(runtime) ||
        !/^[a-zA-Z0-9_.-]{1,48}$/.test(display || '')) return () => {};
    const endpoint = path.join(runtime, 'dana-menu-' + display);
    const hidden = new Set();
    let client, timer, retry, last, stopped = false, revision = 0;

    function restore() {
        for (const win of hidden) if (!win.isDestroyed()) win.setMenuBarVisibility(true);
        hidden.clear();
    }

    function snapshot(win) {
        let count = 0;
        const commands = new Map();
        function children(menu, depth, enabled) {
            if (depth > 5) throw new RangeError();
            const rows = [];
            for (const item of menu.items) {
                if (!item.visible) continue;
                if (++count > 512) throw new RangeError();
                if (item.type === 'separator') {
                    if (depth) rows.push({separator: true});
                    continue;
                }
                const label = item.label.replace(/&&|&/g, s => s === '&&' ? '&' : '').trim();
                if (!label) throw new RangeError();
                const row = {label, enabled: enabled && item.enabled};
                if (item.submenu) {
                    row.children = children(item.submenu, depth + 1, row.enabled);
                } else {
                    if (!depth) throw new RangeError();
                    row.id = count;
                    if (row.enabled) commands.set(count, item);
                    if (item.type === 'checkbox' || item.type === 'radio') row.checked = item.checked;
                    const key = item.accelerator || item.getDefaultRoleAccelerator?.();
                    if (key) row.shortcut = key.replace(/CommandOrControl|CmdOrCtrl|Control/g, 'Ctrl');
                }
                rows.push(row);
            }
            return rows;
        }
        let items = [];
        try {
            const menu = Menu.getApplicationMenu();
            if (menu) items = children(menu, 0, true);
            if (Buffer.byteLength(JSON.stringify(items)) > 127 * 1024) items = [];
        } catch {
            items = [];
        }
        return {win, commands, items, signature: JSON.stringify(items)};
    }

    function update() {
        if (!client || client.destroyed || client.connecting || client.writableNeedDrain) return;
        const win = BrowserWindow.getFocusedWindow();
        if (!win || win.isDestroyed()) return;
        const next = snapshot(win);
        if (last && last.win === win && last.signature === next.signature &&
            [...last.commands].every(([id, item]) => item === next.commands.get(id))) return;
        last = next;
        if (!next.items.length) restore();
        client.write(JSON.stringify({revision: ++revision, items: next.items}) + '\n');
    }

    function receive(message) {
        if (!last || last.win.isDestroyed() || !last.items.length) return;
        const win = last.win;
        if (message.accepted === revision) {
            if (win.isMenuBarVisible()) {
                hidden.add(win);
                win.setMenuBarVisibility(false);
            }
            return;
        }
        if (message.revision !== revision || BrowserWindow.getFocusedWindow() !== win) return;
        const target = last.commands.get(message.invoke);
        update();
        if (message.revision !== revision || !target || !target.visible || !target.enabled) return;
        target.click(target, win, {});
        update();
    }

    function connect() {
        let buffer = '';
        client = net.createConnection(endpoint);
        client.unref();
        client.setEncoding('utf8');
        client.once('connect', () => {
            update();
            timer = setInterval(update, 450);
            timer.unref();
        });
        client.on('data', chunk => {
            buffer += chunk;
            while (buffer.includes('\n')) {
                const end = buffer.indexOf('\n');
                let message;
                try { message = JSON.parse(buffer.slice(0, end)); }
                catch { return client.destroy(); }
                buffer = buffer.slice(end + 1);
                if (message) receive(message);
            }
            if (buffer.length > 1024) client.destroy();
        });
        client.on('error', () => client.destroy());
        client.once('close', () => {
            clearInterval(timer);
            restore();
            last = undefined;
            if (!stopped) {
                retry = setTimeout(connect, 2500);
                retry.unref();
            }
        });
    }
    function stop() {
        stopped = true;
        app.off('browser-window-focus', update);
        app.off('before-quit', stop);
        clearTimeout(retry);
        clearInterval(timer);
        client?.destroy();
        restore();
    }
    app.on('browser-window-focus', update);
    app.once('before-quit', stop);
    connect();
    return stop;
};
