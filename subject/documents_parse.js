// Documents listed on a page of the forge (subject, given files...)
const EXTENSIONS = /\.(pdf|html?|tar\.gz|tgz|tar|zip)$/i;
const NAME_IN_TEXT = /[^\s/\\"'<>]+\.(?:pdf|html?|tar\.gz|tgz|tar|zip)\b/i;

function stripTags(text) {
  return text.replace(/<[^>]*>/g, ' ').replace(/&amp;/g, '&').replace(/&nbsp;/g, ' ').replace(/\s+/g, ' ').trim();
}

// Name of a document : the visible text of its card, else the end of its link
function nameOf(text, href) {
  const fromText = NAME_IN_TEXT.exec(text);
  if (fromText) return fromText[0];
  try {
    const last = decodeURIComponent(new URL(href, 'http://x').pathname.split('/').filter(Boolean).pop() || '');
    if (EXTENSIONS.test(last)) return last;
  } catch (error) { /* not a file link */ }
  return null;
}

// [{ name, url }] in the order of the page
function parseDocuments(html, baseUrl) {
  const documents = [];
  const seen = new Set();
  for (const match of html.matchAll(/<a\b[^>]*?href="([^"#]+)"[^>]*>([\s\S]*?)<\/a>/gi)) {
    const name = nameOf(stripTags(match[2]), match[1]);
    if (name === null) continue;
    let url;
    try { url = new URL(match[1].replace(/&amp;/g, '&'), baseUrl).href; } catch (error) { continue; }
    if (seen.has(url + name)) continue;
    seen.add(url + name);
    documents.push({ name, url });
  }
  return documents;
}

// Dyslexic versions are never used
const isDyslexic = (document) => /dyslex/i.test(document.name);
const isSubject = (document) => /\.(pdf|html?)$/i.test(document.name);
const isArchive = (document) => /\.(tar\.gz|tgz|tar|zip)$/i.test(document.name);

// { subject, given } : first usable document of each kind, or null
function classify(documents) {
  const usable = documents.filter((document) => !isDyslexic(document));
  return {
    subject: usable.find(isSubject) || null,
    given: usable.find(isArchive) || null,
  };
}

module.exports = { parseDocuments, classify };
