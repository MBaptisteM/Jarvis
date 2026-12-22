const { chromium, request: playwrightRequest } = require('playwright');
const fs = require('fs');
const path = require('path');
const { parseGraph, graphToTsv } = require('./graph_parse.js');
const { parseDocuments, classify } = require('./documents_parse.js');
const { pdfToText } = require('./pdf_text.js');

const GRAPH_MAX_PAGES = 30;
const GRAPH_MAX_DEPTH = 3;

// Subject and given files listed on a page, whatever their names are.
// page : browser page (html subjects only), requests : plain http session
async function saveDocuments(page, requests, page_url, folder, wanted) {
  const saved = { subject: false, given: false };
  let documents;
  try {
    const listing = await requests.get(page_url);
    if (!listing.ok()) return saved;
    documents = classify(parseDocuments(await listing.text(), page_url));
  } catch (error) {
    return saved;
  }
  const { subject, given } = documents;
  fs.mkdirSync(folder, { recursive: true });

  if (wanted.subject && subject !== null) {
    if (/\.html?$/i.test(subject.name) && page !== null) {
      const response = await page.goto(subject.url);
      if (!response || response.ok()) {
        fs.writeFileSync(path.join(folder, 'subject.html'), await page.content(), 'utf-8');
        saved.subject = true;
      }
    } else if (/\.pdf$/i.test(subject.name)) {
      const file = await requests.get(subject.url);
      if (file.ok()) {
        const pdf_path = path.join(folder, 'subject.pdf');
        fs.writeFileSync(pdf_path, await file.body());
        fs.writeFileSync(path.join(folder, 'subject.txt'), await pdfToText(pdf_path), 'utf-8');
        fs.rmSync(pdf_path, { force: true });
        saved.subject = true;
      }
    }
  }

  if (wanted.given && given !== null) {
    const file = await requests.get(given.url);
    if (file.ok()) {
      fs.writeFileSync(path.join(folder, 'assets.tar.gz'), await file.body());
      saved.given = true;
    }
  }
  return saved;
}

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

  if (!mode || !url || !subject_path) {
    console.error("Usage: node get_subject.js <auth|run|download> <url>");
    process.exit(1);
  }

  let other_path = process.argv[6] ?? subject_path;
  if (other_path.trim() === ""){
      other_path = subject_path;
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

  else if (mode === "graph") {
    // Look for the graph of a project, starting on its root page
    if (!fs.existsSync(auth_path)) {
      console.error("ERROR Impossible to find auth.json, please auth before");
      process.exit(1);
    }

    const browser = await launchBrowser({ headless: true });
    const context = await browser.newContext({ storageState: auth_path });
    const page = await context.newPage();

    const start = new URL(url);
    const prefix = start.pathname.replace(/\/+$/, '');
    const queue = [[start.href, 0]];
    const visited = new Set();
    let graph = null;
    let graph_url = '';

    while (queue.length > 0 && graph === null && visited.size < GRAPH_MAX_PAGES) {
      const [current, depth] = queue.shift();
      if (visited.has(current)) continue;
      visited.add(current);

      let content = '';
      try {
        await page.goto(current);
        if ((await page.content()).includes('mermaid'))
          await page.waitForSelector('pre.mermaid g.node', { timeout: 5000 }).catch(() => {});
        content = await page.content();
      } catch (error) {
        continue;
      }

      graph = parseGraph(content);
      if (graph !== null) {
        graph_url = current;
        break;
      }
      if (depth >= GRAPH_MAX_DEPTH) continue;

      for (const match of content.matchAll(/href="([^"#]+)"/g)) {
        let link;
        try { link = new URL(match[1], current); } catch (error) { continue; }
        const inside = link.pathname === prefix || link.pathname.startsWith(prefix + '/');
        if (link.origin === start.origin && inside && !/\.[a-z0-9]{2,5}$/i.test(link.pathname))
          queue.push([link.origin + link.pathname, depth + 1]);
      }
    }

    await browser.close();
    if (graph === null) process.exit(2);
    fs.writeFileSync(subject_html_path, graphToTsv(graph, graph_url), 'utf-8');
  }

  else if (mode === "fetch-subject" || mode === "fetch-given") {
    // The page of an exercise lists its documents : 0 saved | 3 none listed
    if (!fs.existsSync(auth_path)) {
      console.error("ERROR Impossible to find auth.json, please auth before");
      process.exit(1);
    }

    const requests = await playwrightRequest.newContext({ storageState: auth_path });
    const subject_mode = mode === "fetch-subject";
    const folder = other_path;
    if (subject_mode) {
      fs.rmSync(path.join(folder, 'subject.txt'), { force: true });
    }

    let browser = null;
    let page = null;
    if (subject_mode) {
      browser = await launchBrowser({ headless: true });
      const context = await browser.newContext({ storageState: auth_path });
      page = await context.newPage();
    }

    const saved = await saveDocuments(page, requests, url, folder,
      { subject: subject_mode, given: !subject_mode });

    if (browser !== null) await browser.close();
    await requests.dispose();
    process.exit((subject_mode ? saved.subject : saved.given) ? 0 : 3);
  }

  else if (mode === "graph-nodes") {
    // Subject and given files of every accessible node of the graph
    if (!fs.existsSync(auth_path)) {
      console.error("ERROR Impossible to find auth.json, please auth before");
      process.exit(1);
    }

    const nodes = fs.readFileSync(subject_html_path, 'utf-8').split('\n')
      .filter((line) => line.startsWith('node\t'))
      .map((line) => line.split('\t'))
      .filter((fields) => fields[5] === '1' && fields[7] !== '');

    const browser = await launchBrowser({ headless: true });
    const context = await browser.newContext({ storageState: auth_path });
    const page = await context.newPage();
    const requests = await playwrightRequest.newContext({ storageState: auth_path });

    for (const fields of nodes) {
      const slug = fields[6];
      const node_url = new URL(fields[7], url).href.replace(/\/+$/, '');
      const folder = path.join(other_path, 'nodes', slug);
      fs.mkdirSync(folder, { recursive: true });

      fs.rmSync(path.join(folder, 'subject.txt'), { force: true });
      const listed = await saveDocuments(page, requests, node_url, folder,
        { subject: true, given: true });
      let saved = listed.subject;
      for (const candidate of saved ? [] : [ node_url + '/' + 'EMBEDDED_subject.html', node_url]) {
        try {
          const response = await page.goto(candidate);
          if (response && !response.ok()) continue;
          fs.writeFileSync(path.join(folder, 'subject.html'), await page.content(), 'utf-8');
          saved = true;
          break;
        } catch (error) { /* next candidate */ }
      }

      try {
        const archive = listed.given ? null : await requests.get(node_url + '/assets.tar.gz');
        if (archive !== null && archive.ok()) fs.writeFileSync(path.join(folder, 'assets.tar.gz'), await archive.body());
      } catch (error) { /* no given files for this node */ }

      console.log('JARVIS_NODE ' + slug + ' ' + (saved ? 'ok' : 'missing'));
    }

    await requests.dispose();
    await browser.close();
  }

  else {
    console.error("ERROR Unknown mode :", mode);
    process.exit(1);
  }
})().catch((error) => {
  console.error("ERROR Browser automation failed:", error.message);
  process.exit(1);
});