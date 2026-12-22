// Read the graph (mermaid state diagram) of a forge page
const DEFAULT_WIDTH = 120;
const DEFAULT_HEIGHT = 34.8;
const EDGE_TOLERANCE = 4;

function unescapeHtml(text) {
  return text
    .replace(/&quot;/g, '"')
    .replace(/&#39;/g, "'")
    .replace(/&lt;/g, '<')
    .replace(/&gt;/g, '>')
    .replace(/&amp;/g, '&')
    .replace(/\s+/g, ' ')
    .trim();
}

function slugify(text) {
  return text.toLowerCase().replace(/[^a-z0-9._-]+/g, '-').replace(/^-+|-+$/g, '');
}

// Folder name of a node : last part of its link
function slugOf(href, name) {
  if (href) {
    const last = href.split('?')[0].split('/').filter(Boolean).pop();
    if (last) {
      let decoded = last;
      try { decoded = decodeURIComponent(last); } catch (error) { /* keep raw */ }
      const slug = decoded.replace(/[^A-Za-z0-9._-]+/g, '-').replace(/^-+|-+$/g, '');
      if (slug && slug !== '.' && slug !== '..') return slug;
    }
  }
  return slugify(name) || 'node';
}

function numbers(text) {
  return (text.match(/-?\d+(?:\.\d+)?/g) || []).map(Number);
}

function attribute(tag, name) {
  const match = new RegExp('\\s' + name + '="([^"]*)"').exec(tag);
  return match ? match[1] : null;
}

// Nodes : boxes of the exercises (start circle is not one of them)
function parseNodes(html) {
  const nodes = [];
  const marker = /class="node statediagram-state/g;
  let found;
  while ((found = marker.exec(html)) !== null) {
    const before = html.lastIndexOf('<g transform="translate(', found.index);
    if (before < 0) continue;
    const open = html.slice(before, found.index);
    const position = /translate\(\s*(-?[\d.]+)\s*,\s*(-?[\d.]+)\s*\)/.exec(open);
    if (!position) continue;

    let end = html.indexOf('</foreignObject>', found.index);
    if (end < 0) end = Math.min(html.length, found.index + 4000);
    const chunk = html.slice(found.index, end);

    const flags = /_required=(true|false)\/_validated=(true|false)\/_accessible=(true|false)\//.exec(open);
    const label = /class="nodeLabel">([\s\S]*?)<\/span>/.exec(chunk);
    const name = unescapeHtml(label ? label[1].replace(/<[^>]*>/g, '') : '');
    const link = /<a\s[^>]*?href="([^"]*)"/.exec(chunk);
    const rect = /<rect\s[^>]*>/.exec(chunk);
    const href = link ? unescapeHtml(link[1]) : '';

    nodes.push({
      x: Number(position[1]),
      y: Number(position[2]),
      width: Number((rect && attribute(rect[0], 'width')) || DEFAULT_WIDTH),
      height: Number((rect && attribute(rect[0], 'height')) || DEFAULT_HEIGHT),
      required: flags ? flags[1] === 'true' : false,
      validated: flags ? flags[2] === 'true' : false,
      accessible: flags ? flags[3] === 'true' && href !== '' : href !== '',
      name,
      href,
    });
  }
  return nodes;
}

function parseStart(html) {
  const starts = [];
  const regex = /<g transform="translate\(\s*(-?[\d.]+)\s*,\s*(-?[\d.]+)\s*\)"\s+id="state-root_start[^"]*"/g;
  let found;
  while ((found = regex.exec(html)) !== null)
    starts.push({ x: Number(found[1]), y: Number(found[2]), height: 14 });
  return starts;
}

function parseEdges(html) {
  const edges = [];
  const regex = /id="edge\d+"\s+d="([^"]*)"/g;
  let found;
  while ((found = regex.exec(html)) !== null) {
    const values = numbers(found[1]);
    if (values.length >= 4)
      edges.push({ from: [values[0], values[1]], to: [values[values.length - 2], values[values.length - 1]] });
  }
  return edges;
}

function stats(html, kind) {
  const regex = new RegExp('graph-' + kind + '-node">\\s*(\\d+)\\s*/\\s*(\\d+)');
  const match = regex.exec(html);
  return match ? [Number(match[1]), Number(match[2])] : null;
}

// Node under a point of an edge : 'bottom' for the start of an arrow
function nodeAt(boxes, point, side) {
  for (const box of boxes) {
    const edge = side === 'bottom' ? box.y + box.height / 2 : box.y - box.height / 2;
    if (Math.abs(point[1] - edge) <= EDGE_TOLERANCE
        && Math.abs(point[0] - box.x) <= box.width / 2 + EDGE_TOLERANCE)
      return box;
  }
  return null;
}

// null if there is no graph in the page
function parseGraph(html) {
  if (!html || !html.includes('statediagram')) return null;

  const nodes = parseNodes(html);
  if (nodes.length === 0) return null;

  const levels = [...new Set(nodes.map((node) => Math.round(node.y)))].sort((a, b) => a - b);
  nodes.sort((a, b) => a.y - b.y || a.x - b.x);
  nodes.forEach((node, index) => {
    node.id = index;
    node.level = levels.indexOf(Math.round(node.y)) + 1;
    node.parents = [];
  });

  const starts = parseStart(html);
  for (const edge of parseEdges(html)) {
    const target = nodeAt(nodes, edge.to, 'top');
    if (target === null) continue;
    const source = nodeAt(nodes, edge.from, 'bottom');
    if (source !== null && source !== target && !target.parents.includes(source.id))
      target.parents.push(source.id);
  }
  void starts;

  const required = nodes.filter((node) => node.required);
  const optional = nodes.filter((node) => !node.required);
  const count = (list) => list.filter((node) => node.validated).length;

  for (const node of nodes) {
    node.slug = slugOf(node.href, node.name);
  }
  // Same slug twice : folders must differ
  const seen = new Map();
  for (const node of nodes) {
    const times = seen.get(node.slug) || 0;
    seen.set(node.slug, times + 1);
    if (times > 0) node.slug += '-' + (times + 1);
  }

  return {
    required: stats(html, 'required') || [count(required), required.length],
    optional: stats(html, 'optional') || [count(optional), optional.length],
    nodes,
  };
}

// One line per fact, easy to read from C
function graphToTsv(graph, url) {
  const lines = [['graph', url, graph.required[0], graph.required[1], graph.optional[0], graph.optional[1]].join('\t')];
  for (const node of graph.nodes) {
    lines.push([
      'node', node.id, node.level, node.required ? 1 : 0, node.validated ? 1 : 0,
      node.accessible ? 1 : 0, node.slug, node.href, node.name, node.parents.join(','),
    ].join('\t'));
  }
  return lines.join('\n') + '\n';
}

module.exports = { parseGraph, graphToTsv, slugOf };
