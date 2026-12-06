// Offline QR encoder for the management page.
//
// Only what the page needs: byte mode, error correction M, versions 1-6
// (106 bytes of payload), automatic mask selection. The page ships inside the
// firmware image, so this stays small instead of pulling in a full QR library.
const QR_VERSIONS = [
  null,
  { total: 26, blocks: [[1, 16]] },
  { total: 44, blocks: [[1, 28]] },
  { total: 70, blocks: [[1, 44]] },
  { total: 100, blocks: [[2, 32]] },
  { total: 134, blocks: [[2, 43]] },
  { total: 172, blocks: [[4, 27]] },
];
const QR_ALIGNMENT = { 2: [6, 18], 3: [6, 22], 4: [6, 26], 5: [6, 30], 6: [6, 34] };

function qrGfMultiply(a, b) {
  let result = 0;
  for (let i = 7; i >= 0; --i) {
    result = ((result << 1) ^ ((result >>> 7) * 0x11d)) & 0xff;
    result ^= ((b >>> i) & 1) * a;
  }
  return result;
}

function qrDivisor(degree) {
  const result = new Array(degree).fill(0);
  result[degree - 1] = 1;
  let root = 1;
  for (let i = 0; i < degree; ++i) {
    for (let j = 0; j < degree; ++j) {
      result[j] = qrGfMultiply(result[j], root);
      if (j + 1 < degree) result[j] ^= result[j + 1];
    }
    root = qrGfMultiply(root, 0x02);
  }
  return result;
}

function qrRemainder(data, divisor) {
  const result = new Array(divisor.length).fill(0);
  for (const value of data) {
    const factor = value ^ result.shift();
    result.push(0);
    for (let i = 0; i < divisor.length; ++i) result[i] ^= qrGfMultiply(divisor[i], factor);
  }
  return result;
}

function qrDataCount(version) {
  return QR_VERSIONS[version].blocks.reduce((total, [count, length]) => total + count * length, 0);
}

function qrEccCount(version) {
  const total = QR_VERSIONS[version].total - qrDataCount(version);
  const blocks = QR_VERSIONS[version].blocks.reduce((sum, [count]) => sum + count, 0);
  return total / blocks;
}

function qrVersionFor(length) {
  for (let version = 1; version < QR_VERSIONS.length; ++version) {
    if (12 + length * 8 <= qrDataCount(version) * 8) return version;
  }
  return 0;
}

function qrCodewords(text, version) {
  const bytes = Array.from(new TextEncoder().encode(text));
  const capacity = qrDataCount(version);
  const bits = [];
  const append = (value, count) => {
    for (let i = count - 1; i >= 0; --i) bits.push((value >>> i) & 1);
  };
  append(4, 4);
  append(bytes.length, 8);
  for (const byte of bytes) append(byte, 8);
  append(0, Math.min(4, capacity * 8 - bits.length));
  while (bits.length % 8) bits.push(0);
  const data = [];
  for (let i = 0; i < bits.length; i += 8) data.push(parseInt(bits.slice(i, i + 8).join(''), 2));
  for (let pad = 0; data.length < capacity; ++pad) data.push(pad % 2 ? 0x11 : 0xec);

  const blocks = [];
  let offset = 0;
  for (const [count, length] of QR_VERSIONS[version].blocks) {
    for (let i = 0; i < count; ++i) {
      blocks.push({ data: data.slice(offset, offset + length) });
      offset += length;
    }
  }
  const divisor = qrDivisor(qrEccCount(version));
  for (const block of blocks) block.ecc = qrRemainder(block.data, divisor);

  const result = [];
  const longest = Math.max(...blocks.map(block => block.data.length));
  for (let i = 0; i < longest; ++i) {
    for (const block of blocks) if (i < block.data.length) result.push(block.data[i]);
  }
  for (let i = 0; i < divisor.length; ++i) {
    for (const block of blocks) result.push(block.ecc[i]);
  }
  return result;
}

function qrFormatBits(mask) {
  // Error correction M is 0b00, so the five data bits are just the mask index.
  let value = mask;
  for (let i = 0; i < 10; ++i) value = ((value << 1) ^ ((value >>> 9) * 0x537)) & 0x7fff;
  return ((mask << 10) | value) ^ 0x5412;
}

function qrNewGrid(version) {
  const size = version * 4 + 17;
  const modules = Array.from({ length: size }, () => new Array(size).fill(false));
  const reserved = Array.from({ length: size }, () => new Array(size).fill(false));
  const set = (x, y, dark) => {
    if (x < 0 || y < 0 || x >= size || y >= size) return;
    modules[y][x] = dark;
    reserved[y][x] = true;
  };
  const finder = (cx, cy) => {
    for (let y = -4; y <= 4; ++y) {
      for (let x = -4; x <= 4; ++x) {
        const distance = Math.max(Math.abs(x), Math.abs(y));
        set(cx + x, cy + y, distance !== 2 && distance !== 4);
      }
    }
  };
  finder(3, 3);
  finder(size - 4, 3);
  finder(3, size - 4);

  for (let i = 8; i < size - 8; ++i) {
    set(6, i, i % 2 === 0);
    set(i, 6, i % 2 === 0);
  }

  const centers = QR_ALIGNMENT[version];
  if (centers) {
    for (const cy of centers) {
      for (const cx of centers) {
        const corner = (cx === 6 && cy === 6) || (cx === 6 && cy === size - 7) ||
          (cx === size - 7 && cy === 6);
        if (corner) continue;
        for (let y = -2; y <= 2; ++y) {
          for (let x = -2; x <= 2; ++x) {
            set(cx + x, cy + y, Math.max(Math.abs(x), Math.abs(y)) !== 1);
          }
        }
      }
    }
  }

  // Format information and the dark module are drawn per mask, but their
  // modules must stay out of the data area.
  for (let i = 0; i <= 8; ++i) {
    reserved[8][i] = reserved[i][8] = true;
  }
  for (let i = 0; i < 8; ++i) {
    reserved[8][size - 1 - i] = reserved[size - 1 - i][8] = true;
  }
  return { size, modules, reserved };
}

function qrPlaceFormat(grid, mask) {
  const { size, modules, reserved } = grid;
  const bits = qrFormatBits(mask);
  const bit = index => ((bits >>> index) & 1) !== 0;
  const set = (x, y, dark) => {
    modules[y][x] = dark;
    reserved[y][x] = true;
  };
  for (let i = 0; i <= 5; ++i) set(8, i, bit(i));
  set(8, 7, bit(6));
  set(8, 8, bit(7));
  set(7, 8, bit(8));
  for (let i = 9; i < 15; ++i) set(14 - i, 8, bit(i));
  for (let i = 0; i < 8; ++i) set(size - 1 - i, 8, bit(i));
  for (let i = 8; i < 15; ++i) set(8, size - 15 + i, bit(i));
  set(8, size - 8, true);
}

function qrMask(mask, x, y) {
  switch (mask) {
    case 0: return (x + y) % 2 === 0;
    case 1: return y % 2 === 0;
    case 2: return x % 3 === 0;
    case 3: return (x + y) % 3 === 0;
    case 4: return (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0;
    case 5: return ((x * y) % 2) + ((x * y) % 3) === 0;
    case 6: return (((x * y) % 2) + ((x * y) % 3)) % 2 === 0;
    default: return (((x + y) % 2) + ((x * y) % 3)) % 2 === 0;
  }
}

function qrPenalty(modules) {
  const size = modules.length;
  let score = 0;
  const line = values => {
    let run = 1;
    for (let i = 1; i <= values.length; ++i) {
      if (i < values.length && values[i] === values[i - 1]) ++run;
      else {
        if (run >= 5) score += 3 + run - 5;
        run = 1;
      }
    }
    const text = values.map(v => (v ? '1' : '0')).join('');
    for (let i = 0; i + 11 <= text.length; ++i) {
      const window = text.slice(i, i + 11);
      if (window === '10111010000' || window === '00001011101') score += 40;
    }
  };
  for (let y = 0; y < size; ++y) line(modules[y]);
  for (let x = 0; x < size; ++x) line(modules.map(row => row[x]));
  for (let y = 0; y < size - 1; ++y) {
    for (let x = 0; x < size - 1; ++x) {
      const dark = modules[y][x];
      if (dark === modules[y][x + 1] && dark === modules[y + 1][x] && dark === modules[y + 1][x + 1]) score += 3;
    }
  }
  const dark = modules.reduce((total, row) => total + row.filter(Boolean).length, 0);
  const total = size * size;
  score += Math.floor(Math.abs(dark * 20 - total * 10) / total) * 10;
  return score;
}

function qrModules(text) {
  const length = new TextEncoder().encode(text).length;
  const version = qrVersionFor(length);
  if (!version) throw new Error('QR payload too long');
  const codewords = qrCodewords(text, version);
  const bits = [];
  for (const value of codewords) {
    for (let i = 7; i >= 0; --i) bits.push((value >>> i) & 1);
  }
  const base = qrNewGrid(version);
  const { size } = base;
  let index = 0;
  for (let right = size - 1; right >= 1; right -= 2) {
    if (right === 6) right = 5;
    for (let vertical = 0; vertical < size; ++vertical) {
      const upward = ((right + 1) & 2) === 0;
      const y = upward ? size - 1 - vertical : vertical;
      for (let offset = 0; offset < 2; ++offset) {
        const x = right - offset;
        if (!base.reserved[y][x] && index < bits.length) {
          base.modules[y][x] = bits[index] !== 0;
          ++index;
        }
      }
    }
  }

  let best = null;
  for (let mask = 0; mask < 8; ++mask) {
    const modules = base.modules.map(row => row.slice());
    for (let y = 0; y < size; ++y) {
      for (let x = 0; x < size; ++x) {
        if (!base.reserved[y][x] && qrMask(mask, x, y)) modules[y][x] = !modules[y][x];
      }
    }
    const grid = { size, modules, reserved: base.reserved };
    qrPlaceFormat(grid, mask);
    const score = qrPenalty(modules);
    if (!best || score < best.score) best = { mask, modules, score };
  }
  return { size, modules: best.modules };
}

function qrSvg(text, moduleSize = 4, border = 3) {
  const { size, modules } = qrModules(text);
  const extent = (size + border * 2) * moduleSize;
  let path = '';
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      if (!modules[y][x]) continue;
      const left = (x + border) * moduleSize;
      const top = (y + border) * moduleSize;
      path += `M${left} ${top}h${moduleSize}v${moduleSize}h-${moduleSize}z`;
    }
  }
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${extent} ${extent}" width="${extent}" height="${extent}" shape-rendering="crispEdges"><rect width="${extent}" height="${extent}" fill="#fff"/><path d="${path}" fill="#111"/></svg>`;
}
