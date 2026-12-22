// Text of a PDF subject, indentation kept (the tree of files depends on it)
const { spawnSync } = require('child_process');
const fs = require('fs');

const LINE_TOLERANCE = 3;
const SPACE_WIDTH = 3;

// items : [{ str, x, y }] of one page, y grows upwards (pdf.js). Lines top to bottom
function linesFromItems(items) {
  const rows = [];
  for (const item of items) {
    if (!item.str || item.str.trim() === '') continue;
    const row = rows.find((candidate) => Math.abs(candidate.y - item.y) <= LINE_TOLERANCE);
    if (row) row.items.push(item);
    else rows.push({ y: item.y, items: [item] });
  }
  rows.sort((a, b) => b.y - a.y);
  if (rows.length === 0) return [];

  const left = Math.min(...rows.map((row) => Math.min(...row.items.map((item) => item.x))));
  return rows.map((row) => {
    row.items.sort((a, b) => a.x - b.x);
    let text = ' '.repeat(Math.round((row.items[0].x - left) / SPACE_WIDTH));
    row.items.forEach((item, index) => {
      if (index > 0) text += ' ';
      text += item.str.trim();
    });
    return text;
  });
}

// pdftotext when installed, else pdf.js (npm package of Jarvis)
async function pdfToText(file) {
  const result = spawnSync('pdftotext', ['-layout', file, '-'], { encoding: 'utf8', maxBuffer: 256 * 1024 * 1024 });
  if (!result.error && result.status === 0 && result.stdout.trim() !== '') return result.stdout;

  const pdfjs = await import('pdfjs-dist/legacy/build/pdf.mjs');
  const document = await pdfjs.getDocument({
    data: new Uint8Array(fs.readFileSync(file)),
    useSystemFonts: true,
    verbosity: 0,
  }).promise;

  const pages = [];
  for (let number = 1; number <= document.numPages; number++) {
    const content = await (await document.getPage(number)).getTextContent();
    const items = content.items.map((item) => ({ str: item.str, x: item.transform[4], y: item.transform[5] }));
    pages.push(linesFromItems(items).join('\n'));
  }
  return pages.join('\f');
}

module.exports = { pdfToText, linesFromItems };
