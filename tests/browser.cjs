// Run with Playwright available on NODE_PATH. No book leaves localhost.
const { chromium, webkit } = require('playwright');
const fs = require('node:fs/promises');
const assert = require('node:assert/strict');
const { spawn } = require('node:child_process');
const { once } = require('node:events');
const os = require('node:os');
const path = require('node:path');

function serverURL(server) {
    return new Promise((resolve, reject) => {
        const timer = setTimeout(() => reject(new Error('Server did not start in 5s')), 5000);
        const fail = reason => { clearTimeout(timer); reject(new Error(`Server failed to start: ${reason}`)); };
        server.once('error', fail);
        server.once('exit', fail);
        server.stdout.once('data', data => {
            clearTimeout(timer);
            server.off('exit', fail);
            resolve(String(data).trim());
        });
    });
}

async function exercise(engine, mobile, executablePath) {
    const root = await fs.mkdtemp(path.join(os.tmpdir(), 'pd-browser-'));
    const server = spawn('build/pocketdrop', [root]);
    let browser;
    try {
        const url = new URL(await serverURL(server));
        browser = await engine.launch({executablePath});
        const page = await browser.newPage({viewport: mobile ? {width: 375, height: 812} : {width: 1152, height: 800},
                                           locale: mobile ? 'en-US' : 'ru-RU',
                                           isMobile: mobile, hasTouch: mobile});
        page.setDefaultTimeout(7500);
        const errors = [];
        page.on('pageerror', e => errors.push(e.message));
        page.on('request', r => { if (!r.url().startsWith(url.origin + '/')) errors.push(r.url()); });
        await page.goto(mobile ? url.href : url.origin);
        const version = (await fs.readFile('VERSION', 'utf8')).trim();
        assert.ok(await page.getByText(version, {exact:true}).isVisible());
        const language = async lang => {
            await page.click(`#languages button[lang=${lang}]`);
            assert.equal(await page.getAttribute('html', 'lang'), lang);
            assert.equal(await page.getAttribute('[aria-pressed=true]', 'lang'), lang);
        };
        assert.equal(await page.getAttribute('html', 'lang'), mobile ? 'en' : 'ru');
        if (!mobile) {
            const wrong = url.hash === '#000000' ? '123456' : '000000';
            await page.fill('#pin', wrong);
            await page.click('#submit');
            await page.getByText('Код не подошёл', {exact:false}).waitFor();
            await language('en');
            assert.match(await page.innerText('#error'), /Incorrect code/);
            assert.equal(await page.inputValue('#pin'), wrong);
            await page.reload();
            assert.equal(await page.innerText('#submit'), 'Connect');
            await page.fill('#pin', url.hash.slice(1));
            await page.click('#submit');
        }
        await page.waitForSelector('#choose');
        assert.equal(new URL(page.url()).hash, '');
        assert.equal(await page.innerText('#choose'), 'Choose books');
        await language('ru');
        const content = Buffer.alloc(1024 * 1024 + 37, 0xab);
        const file = (name, buffer = content) => ({name, buffer, mimeType:'application/octet-stream'});
        const chooser = page.waitForEvent('filechooser');
        await page.click('#choose');
        await (await chooser).setFiles([file('Война и мир.epub'), file('ignore.app'), file('Война и мир.epub'),
                                       file('Очень длинное название книги с пробелами и знаком плюс +.FB2.ZIP')]);
        await page.getByText('Сохранено 2 из 4').waitFor();
        await page.getByText('Файл уже есть', {exact:false}).waitFor();
        assert.deepEqual(await fs.readFile(path.join(root, 'Books/Inbox/Война и мир.epub')), content);
        assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
        if (process.env.PREVIEW)
            await page.screenshot({path:path.join(process.env.PREVIEW, engine.name()+'.png'), fullPage:true});
        await page.route('**/upload', route => route.abort(), {times:1});
        await page.setInputFiles('#files', [file('retry.txt'), file('after.pdf')]);
        await page.waitForSelector('#resume');
        await language('en');
        assert.equal(await page.innerText('#summary'), 'Paused. Saved 2 of 6');
        assert.equal(await page.innerText('#resume'), 'Resume');
        assert.match(await page.innerText('#queue'), /File already exists/);
        assert.match(await page.innerText('#queue'), /Connection lost/);
        let release;
        const hold = new Promise(resolve => { release = resolve; });
        await page.route('**/upload', async route => { await hold; await route.continue(); }, {times:1});
        await page.click('#resume');
        assert.equal(await page.isVisible('#resume'), false);
        assert.equal(await page.isVisible('#skip'), false);
        await language('ru');
        assert.equal(await page.locator('.busy progress').getAttribute('aria-label'), 'Передано');
        release();
        await page.getByText('Сохранено 4 из 6').waitFor();
        await page.route('**/upload', route => route.fulfill({status:503}), {times:1});
        await page.setInputFiles('#files', [file('skip.pdf'), file('final.epub')]);
        await page.getByText('Ридер занят', {exact:false}).waitFor();
        await page.click('#skip');
        await page.getByText('Готово. Сохранено 5 из 8 · Пропущено: 3').waitFor();
        assert.equal((await fs.readdir(path.join(root, 'Books/Inbox'))).length, 5);
        await page.route('**/upload', route => route.fulfill({status:507}), {times:1});
        await page.setInputFiles('#files', [file('again.pdf')]);
        await page.getByText('Недостаточно места', {exact:false}).waitFor();
        await language('en');
        await page.getByText('Not enough space on the reader').waitFor();
        const stalled = new Promise(resolve => { release = resolve; });
        await page.route('**/upload', async route => { await stalled; await route.continue(); }, {times:1});
        await page.getByRole('button', {name:'Retry', exact:true}).click();
        assert.doesNotMatch(await page.innerText('#summary'), /Done/);
        release();
        await page.getByText('Done. Saved 6 of 9 · Skipped: 3').waitFor();
        await language('ru');
        await page.getByText('Готово. Сохранено 6 из 9 · Пропущено: 3').waitFor();
        assert.equal((await fs.readdir(path.join(root, 'Books/Inbox'))).length, 6);
        assert.deepEqual(errors, []);
        console.log(engine.name(), mobile ? 'QR + mobile' : 'manual PIN + desktop', 'OK');
    } finally {
        if (browser) await browser.close();
        if (server.pid && server.exitCode === null && server.signalCode === null) {
            const exited = once(server, 'exit');
            server.kill();
            await exited;
        }
        await fs.rm(root, {force:true, recursive:true});
    }
}

Promise.all([exercise(chromium, false, process.env.CHROMIUM), exercise(webkit, true, process.env.WEBKIT)])
    .catch(e => { console.error(e); process.exitCode = 1; });
