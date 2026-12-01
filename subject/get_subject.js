const { chromium, request: playwrightRequest } = require('playwright');
const fs = require('fs');

function launchBrowser(options) {
  const executablePath = process.env.JARVIS_CHROMIUM_EXECUTABLE_PATH;
  return chromium.launch({
    ...options,
    ...(executablePath ? { executablePath } : {})
  });
}

(async () => {
  const mode = process.argv[2];
  const url = process.argv[3];
  const subject_path = process.argv[4];
  const file_name = process.argv[5] ?? null;

  let other_path = process.argv[6] ?? subject_path;
  if (other_path.trim() === ""){
      other_path = subject_path;
  }

  if (!mode || !url || !subject_path) {
    console.error("Usage: node get_subject.js <auth|run|download> <url>");
    process.exit(1);
  }

  const auth_path = subject_path + '/auth.json';
  let subject_html_path = other_path + '/subject.html';
  if (file_name != null)
    subject_html_path = other_path + '/' + file_name;

  if (mode === "auth") {
    console.log("JARVIS_AUTH_WINDOW");

    const browser = await launchBrowser({ headless: false });
    const context = await browser.newContext();
    const page = await context.newPage();

    await page.goto(url);

    page.on('close', async () => {
      await context.storageState({ path: auth_path });
      console.log("Auth saved !");

      await browser.close();
      process.exit(0);
    });
  }

  else if (mode === "run") {
    if (!fs.existsSync(auth_path)) {
      console.error("ERROR Impossible to find auth.json, please auth before");
      process.exit(1);
    }

    const browser = await launchBrowser({ headless: true });
    const context = await browser.newContext({
      storageState: auth_path
    });

    const page = await context.newPage();
    await page.goto(url);

    const content = await page.content();

    fs.writeFileSync(subject_html_path, content, 'utf-8');

    await browser.close();
  }

  else if (mode === "download") {
    if (!fs.existsSync(auth_path)) {
      console.error("ERROR Impossible to find auth.json, please auth before");
      process.exit(1);
    }

    const context = await playwrightRequest.newContext({
      storageState: auth_path
    });

    try {
      const response = await context.get(url);

      if (response.status() === 404) {
        await context.dispose();
        process.exit(1);
      }

      if (!response.ok()) {
        console.error(`HTTP ERROR : ${response.status()}`);
        await context.dispose();
        process.exit(-1);
      }

      const buffer = await response.body();

      const fileName = url.split('/').pop() || 'file.gz';
      const filePath = `${subject_path}/${fileName}`;

      fs.writeFileSync(filePath, buffer);
    } catch (err) {
      console.error("ERROR Impossible to get the given files :", err.message);
      process.exit(-1);
    }

    await context.dispose();
  }

  else {
    console.error("ERROR Unknown mode :", mode);
    process.exit(1);
  }
})().catch((error) => {
  console.error("ERROR Browser automation failed:", error.message);
  process.exit(1);
});