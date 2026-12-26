// Con el build WebGL servido por HTTP y Playwright instalado, ejecutar
// node tools/pruebas/prueba_abrir_web.cjs <URL de whisk3d.html> [proyecto.w3d]
const assert = require('node:assert/strict');
const path = require('node:path');
const { chromium } = require('playwright');

async function test(url, file) {
    const browser = await chromium.launch({
        executablePath: process.env.CHROME_BIN,
        args: ['--enable-unsafe-swiftshader', '--use-gl=angle', '--use-angle=swiftshader'],
    });
    try {
        const page = await browser.newPage();
        const errors = [];
        page.on('pageerror', error => errors.push(error.message));
        await page.goto(url);
        await page.locator('#loader.hidden').waitFor({ state: 'attached' });
        await page.waitForFunction(() => document.title.includes('Pre-Alpha'));
        await page.locator('canvas').focus();
        await page.keyboard.press('ArrowDown'); // Inicio, segunda fila: Abrir.
        await page.keyboard.press('Enter');
        const dialog = page.locator('#w3d-pick');
        const choosing = page.waitForEvent('filechooser');
        await dialog.locator('button').first().click();
        await (await choosing).setFiles(file);
        const name = path.basename(file);
        await page.waitForFunction(name => document.title.includes(name) ||
            document.querySelector('#loadstatus').textContent.includes('ERROR'), name, { timeout: 90000 });
        assert.deepEqual(errors, []);
        assert.ok((await page.title()).includes(name), await page.locator('#loadstatus').textContent());
    } finally {
        await browser.close();
    }
}

test(process.argv[2], path.resolve(process.argv[3] || path.join(__dirname, 'prueba_shadowmask.w3d')))
    .catch(error => { console.error(error); process.exitCode = 1; });
