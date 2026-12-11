// Exact 1:1 port of src/flag_generator.c (12 classic vexillological layouts)

import { colorDistance, rgbaToHex } from './color_utils.js';
import { createRectObject, createCircleObject, createSvgObject } from './flag_data.js';

const HUE = {
  NEUTRAL: 0,
  RED: 1,
  ORANGE: 2,
  YELLOW: 3,
  GREEN: 4,
  BLUE: 5,
  PURPLE: 6,
};

const VEX_METALS = [
  { rgba: { r: 1.000, g: 1.000, b: 1.000, a: 1.0 }, family: HUE.NEUTRAL, isMetal: true, isVeryDark: false },
  { rgba: { r: 1.000, g: 1.000, b: 1.000, a: 1.0 }, family: HUE.NEUTRAL, isMetal: true, isVeryDark: false },
  { rgba: { r: 1.000, g: 0.804, b: 0.000, a: 1.0 }, family: HUE.YELLOW,  isMetal: true, isVeryDark: false },
  { rgba: { r: 0.957, g: 0.769, b: 0.188, a: 1.0 }, family: HUE.YELLOW,  isMetal: true, isVeryDark: false },
];

const VEX_COLORS = [
  { rgba: { r: 0.000, g: 0.157, b: 0.408, a: 1.0 }, family: HUE.BLUE,    isMetal: false, isVeryDark: true  },
  { rgba: { r: 0.000, g: 0.322, b: 0.706, a: 1.0 }, family: HUE.BLUE,    isMetal: false, isVeryDark: false },
  { rgba: { r: 0.000, g: 0.447, b: 0.808, a: 1.0 }, family: HUE.BLUE,    isMetal: false, isVeryDark: false },
  { rgba: { r: 0.227, g: 0.604, b: 0.851, a: 1.0 }, family: HUE.BLUE,    isMetal: false, isVeryDark: false },
  { rgba: { r: 0.784, g: 0.063, b: 0.180, a: 1.0 }, family: HUE.RED,     isMetal: false, isVeryDark: false },
  { rgba: { r: 0.835, g: 0.169, b: 0.118, a: 1.0 }, family: HUE.RED,     isMetal: false, isVeryDark: false },
  { rgba: { r: 0.541, g: 0.082, b: 0.220, a: 1.0 }, family: HUE.RED,     isMetal: false, isVeryDark: true  },
  { rgba: { r: 0.000, g: 0.420, b: 0.247, a: 1.0 }, family: HUE.GREEN,   isMetal: false, isVeryDark: true  },
  { rgba: { r: 0.000, g: 0.592, b: 0.224, a: 1.0 }, family: HUE.GREEN,   isMetal: false, isVeryDark: false },
  { rgba: { r: 0.102, g: 0.102, b: 0.102, a: 1.0 }, family: HUE.NEUTRAL, isMetal: false, isVeryDark: true  },
  { rgba: { r: 0.910, g: 0.416, b: 0.090, a: 1.0 }, family: HUE.ORANGE,  isMetal: false, isVeryDark: false },
  { rgba: { r: 0.357, g: 0.173, b: 0.435, a: 1.0 }, family: HUE.PURPLE,  isMetal: false, isVeryDark: true  },
];

function randInt(minV, maxV) {
  if (maxV <= minV) return minV;
  return minV + Math.floor(Math.random() * (maxV - minV + 1));
}

function randChance(prob) {
  return Math.random() < prob;
}

function tincturesHarmonize(a, b) {
  if (a.family === b.family) return false;
  if ((a.family === HUE.RED && (b.family === HUE.ORANGE || b.family === HUE.PURPLE)) ||
      (b.family === HUE.RED && (a.family === HUE.ORANGE || a.family === HUE.PURPLE))) {
    return false;
  }
  if ((a.family === HUE.ORANGE && b.family === HUE.PURPLE) ||
      (b.family === HUE.ORANGE && a.family === HUE.PURPLE)) {
    return false;
  }
  if (a.isVeryDark && b.isVeryDark) return false;
  if (colorDistance(a.rgba, b.rgba) < 130.0) return false;
  return true;
}

function pickHarmoniousPalette() {
  let idx1 = randInt(0, VEX_COLORS.length - 1);
  if ((VEX_COLORS[idx1].family === HUE.PURPLE || VEX_COLORS[idx1].family === HUE.ORANGE) && randChance(0.55)) {
    idx1 = randInt(0, 9);
  }
  const c1 = VEX_COLORS[idx1];

  let mIdx = randInt(0, VEX_METALS.length - 1);
  if (c1.family === HUE.ORANGE) mIdx = 0;
  const metal = VEX_METALS[mIdx];
  const metal2 = metal.family === HUE.NEUTRAL ? VEX_METALS[2] : VEX_METALS[0];

  let c2 = VEX_COLORS[0];
  for (let attempt = 0; attempt < 40; attempt++) {
    const idx2 = randInt(0, VEX_COLORS.length - 1);
    if (idx2 === idx1) continue;
    const cand = VEX_COLORS[idx2];
    if (metal.family === HUE.YELLOW && cand.family === HUE.ORANGE) continue;
    if (tincturesHarmonize(c1, cand)) {
      c2 = cand;
      break;
    }
  }
  return { c1, c2, metal, metal2 };
}

function starPoints(cx, cy, points, rOut, rIn) {
  const pts = [];
  for (let i = 0; i < points * 2; i++) {
    const angle = -Math.PI / 2.0 + i * (Math.PI / points);
    const r = i % 2 === 0 ? rOut : rIn;
    pts.push(`${(cx + r * Math.cos(angle)).toFixed(2)},${(cy + r * Math.sin(angle)).toFixed(2)}`);
  }
  return pts.join(' ');
}

function makeStarSvg(points, innerRatio, color) {
  const hex = rgbaToHex(color, false);
  const pts = starPoints(50, 50, points, 48, 48 * innerRatio);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><polygon data-cg-fill="0" fill="${hex}" points="${pts}"/></svg>`;
}

function makeSunSvg(rays, color) {
  const hex = rgbaToHex(color, false);
  const pts = starPoints(50, 50, rays, 48, 28);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><polygon data-cg-fill="0" fill="${hex}" points="${pts}"/><circle data-cg-fill="0" fill="${hex}" cx="50" cy="50" r="24"/></svg>`;
}

function makeCrescentSvg(color, withStar) {
  const hex = rgbaToHex(color, false);
  const star = withStar
    ? `<polygon data-cg-fill="0" fill="${hex}" points="${starPoints(76, 50, 5, 17, 17 * 0.382)}"/>`
    : '';
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><path data-cg-fill="0" fill="${hex}" d="M 73.88 20.49 A 42 42 0 1 0 73.88 79.51 A 34 34 0 1 1 73.88 20.49 Z"/>${star}</svg>`;
}

function makeHoistTriangleSvg(color) {
  const hex = rgbaToHex(color, false);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><polygon data-cg-fill="0" fill="${hex}" points="0,0 100,50 0,100"/></svg>`;
}

function makeDiamondSvg(color) {
  const hex = rgbaToHex(color, false);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><polygon data-cg-fill="0" fill="${hex}" points="50,0 100,50 50,100 0,50"/></svg>`;
}

function makeShieldSvg(fillColor, accentColor) {
  const hex0 = rgbaToHex(fillColor, false);
  const hex1 = rgbaToHex(accentColor, false);
  const star = starPoints(50, 46, 5, 20, 20 * 0.382);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><path data-cg-fill="1" fill="${hex1}" d="M 12 6 H 88 V 44 C 88 73 66 89 50 96 C 34 89 12 73 12 44 Z"/><path data-cg-fill="0" fill="${hex0}" d="M 19 13 H 81 V 44 C 81 68 62 82 50 88 C 38 82 19 68 19 44 Z"/><polygon data-cg-fill="1" fill="${hex1}" points="${star}"/></svg>`;
}

function makeRingStarSvg(color) {
  const hex = rgbaToHex(color, false);
  const star = starPoints(50, 50, 5, 30, 30 * 0.382);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><path data-cg-fill="0" fill="${hex}" fill-rule="evenodd" d="M 50 4 A 46 46 0 1 0 50 96 A 46 46 0 1 0 50 4 Z M 50 13 A 37 37 0 1 1 50 87 A 37 37 0 1 1 50 13 Z"/><polygon data-cg-fill="0" fill="${hex}" points="${star}"/></svg>`;
}

function addStripe(flag, color) {
  flag.stripes.push({ ...color });
}

function addRectObj(flag, color, x, y, w, h, rotRad) {
  const obj = createRectObject(color);
  obj.x_perc = x;
  obj.y_perc = y;
  obj.width_perc = w;
  obj.height_perc = h;
  obj.rot_radians = rotRad;
  obj.locked_ratio = w / Math.max(0.01, h);
  flag.objects.push(obj);
  return obj;
}

function addCircleObj(flag, color, x, y, diamH, aRatio) {
  const obj = createCircleObject(color);
  obj.x_perc = x;
  obj.y_perc = y;
  obj.height_perc = diamH;
  obj.width_perc = diamH / aRatio;
  obj.locked_ratio = obj.width_perc / Math.max(0.01, diamH);
  flag.objects.push(obj);
  return obj;
}

function addSvgObj(flag, svgStr, x, y, wPerc, hPerc) {
  const obj = createSvgObject(svgStr, 1.0, false);
  obj.x_perc = x;
  obj.y_perc = y;
  obj.width_perc = wPerc;
  obj.height_perc = hPerc;
  obj.locked_ratio = wPerc / Math.max(0.01, hPerc);
  flag.objects.push(obj);
  return obj;
}

function addRandomCharge(flag, primaryCol, accentCol, x, y, hPerc, aRatio, allowShield) {
  const kind = randInt(0, allowShield ? 7 : 5);
  let svg;
  switch (kind) {
    case 0:
    case 1: svg = makeStarSvg(5, 0.382, primaryCol); break;
    case 2: svg = makeStarSvg(randChance(0.6) ? 8 : 6, 0.42, primaryCol); break;
    case 3: svg = makeSunSvg(12, primaryCol); break;
    case 4: svg = makeCrescentSvg(primaryCol, randChance(0.75)); break;
    case 5: svg = makeStarSvg(4, 0.30, primaryCol); break;
    case 6: svg = makeRingStarSvg(primaryCol); break;
    default: svg = makeShieldSvg(primaryCol, accentCol || primaryCol); break;
  }
  addSvgObj(flag, svg, x, y, hPerc / aRatio, hPerc);
}

export function generateRandomFlag() {
  const ratios = [
    [3, 2], [3, 2], [3, 2],
    [2, 1], [2, 1],
    [5, 3], [8, 5],
  ];
  const [ratio_x, ratio_y] = ratios[randInt(0, ratios.length - 1)];
  const aRatio = ratio_x / ratio_y;
  const pal = pickHarmoniousPalette();

  const flag = {
    ratio_x,
    ratio_y,
    base_color: { ...pal.c1.rgba },
    orientation: 'horizontal',
    stripes: [],
    objects: [],
    style_name: 'Classic Flag',
  };

  const layout = randInt(0, 11);

  if (layout === 0) {
    flag.style_name = 'Horizontal Tricolor';
    flag.orientation = 'horizontal';
    flag.base_color = { ...pal.metal.rgba };
    const symmetric = randChance(0.25);
    addStripe(flag, pal.c1.rgba);
    addStripe(flag, pal.metal.rgba);
    addStripe(flag, symmetric ? pal.c1.rgba : pal.c2.rgba);
    if (randChance(0.55)) {
      const ch = randChance(0.6) ? pal.c1.rgba : pal.c2.rgba;
      addRandomCharge(flag, ch, pal.metal.rgba, 50, 50, 25, aRatio, true);
    }
  } else if (layout === 1) {
    flag.style_name = 'Vertical Tricolor';
    flag.orientation = 'vertical';
    flag.base_color = { ...pal.metal.rgba };
    const symmetric = randChance(0.25);
    addStripe(flag, pal.c1.rgba);
    addStripe(flag, pal.metal.rgba);
    addStripe(flag, symmetric ? pal.c1.rgba : pal.c2.rgba);
    if (randChance(0.50)) {
      const ch = randChance(0.6) ? pal.c1.rgba : pal.c2.rgba;
      addRandomCharge(flag, ch, pal.metal.rgba, 50, 50, 32, aRatio, true);
    }
  } else if (layout === 2) {
    flag.style_name = 'Canadian Pale';
    flag.base_color = { ...pal.metal.rgba };
    const rightCol = randChance(0.75) ? pal.c1.rgba : pal.c2.rgba;
    addRectObj(flag, pal.c1.rgba, 12.5, 50, 25, 100, 0);
    addRectObj(flag, rightCol, 87.5, 50, 25, 100, 0);
    addRandomCharge(flag, pal.c1.rgba, pal.metal.rgba, 50, 50, 46, aRatio, true);
  } else if (layout === 3) {
    flag.style_name = 'Spanish Fess';
    flag.base_color = { ...pal.metal.rgba };
    const botCol = randChance(0.75) ? pal.c1.rgba : pal.c2.rgba;
    addRectObj(flag, pal.c1.rgba, 50, 12.5, 100, 25, 0);
    addRectObj(flag, botCol, 50, 87.5, 100, 25, 0);
    const cx = randChance(0.4) ? 38 : 50;
    addRandomCharge(flag, pal.c1.rgba, pal.metal.rgba, cx, 50, 36, aRatio, true);
  } else if (layout === 4) {
    const vertical = randChance(0.35);
    flag.style_name = vertical ? 'Vertical Bicolor' : 'Horizontal Bicolor';
    flag.orientation = vertical ? 'vertical' : 'horizontal';
    const topIsMetal = randChance(0.45);
    const first = topIsMetal ? pal.metal.rgba : pal.c1.rgba;
    const second = topIsMetal ? pal.c1.rgba : pal.metal.rgba;
    addStripe(flag, first);
    addStripe(flag, second);
    if (randChance(0.75)) {
      if (!vertical && randChance(0.55)) {
        const ch = topIsMetal ? pal.c1.rgba : pal.metal.rgba;
        addRandomCharge(flag, ch, first, 18, 25, 26, aRatio, false);
      } else {
        addCircleObj(flag, pal.c2.rgba, 50, 50, 44, aRatio);
        addRandomCharge(flag, pal.metal.rgba, pal.c2.rgba, 50, 50, 26, aRatio, false);
      }
    }
  } else if (layout === 5) {
    flag.style_name = 'Nordic Cross';
    const crossX = 34.0;
    const barH = 16.0;
    const barW = barH / aRatio;
    if (randChance(0.65)) {
      const fimH = barH + 9.0;
      const fimW = fimH / aRatio;
      addRectObj(flag, pal.metal.rgba, 50, 50, 100, fimH, 0);
      addRectObj(flag, pal.metal.rgba, crossX, 50, fimW, 100, 0);
      addRectObj(flag, pal.c2.rgba, 50, 50, 100, barH, 0);
      addRectObj(flag, pal.c2.rgba, crossX, 50, barW, 100, 0);
    } else {
      addRectObj(flag, pal.metal.rgba, 50, 50, 100, barH, 0);
      addRectObj(flag, pal.metal.rgba, crossX, 50, barW, 100, 0);
    }
  } else if (layout === 6) {
    const greek = randChance(0.35);
    flag.style_name = greek ? 'Greek Cross' : 'Symmetric Cross';
    if (greek) {
      addRectObj(flag, pal.metal.rgba, 50, 50, 60 / aRatio, 19, 0);
      addRectObj(flag, pal.metal.rgba, 50, 50, 19 / aRatio, 60, 0);
    } else {
      const barH = 18.0;
      const barW = barH / aRatio;
      if (randChance(0.55)) {
        const fimH = barH + 9.0;
        const fimW = fimH / aRatio;
        addRectObj(flag, pal.metal.rgba, 50, 50, 100, fimH, 0);
        addRectObj(flag, pal.metal.rgba, 50, 50, fimW, 100, 0);
        addRectObj(flag, pal.c2.rgba, 50, 50, 100, barH, 0);
        addRectObj(flag, pal.c2.rgba, 50, 50, barW, 100, 0);
      } else {
        addRectObj(flag, pal.metal.rgba, 50, 50, 100, barH, 0);
        addRectObj(flag, pal.metal.rgba, 50, 50, barW, 100, 0);
      }
    }
  } else if (layout === 7) {
    flag.style_name = 'Canton Flag';
    const choices = [2, 5, 7, 9];
    const nStripes = choices[randInt(0, 3)];
    for (let i = 0; i < nStripes; i++) {
      addStripe(flag, i % 2 === 0 ? pal.c1.rgba : pal.metal.rgba);
    }
    const cantonH = nStripes === 2 ? 50.0 : Math.floor((nStripes + 1) / 2) * (100.0 / nStripes);
    let cantonW = nStripes === 2 ? (50.0 / aRatio * 1.15) : 40.0;
    cantonW = Math.max(34.0, Math.min(46.0, cantonW));
    addRectObj(flag, pal.c2.rgba, cantonW / 2, cantonH / 2, cantonW, cantonH, 0);
    if (randChance(0.30)) {
      const star = makeStarSvg(5, 0.382, pal.metal.rgba);
      const sh = cantonH * 0.28;
      const sw = sh / aRatio;
      const cx = cantonW / 2;
      const cy = cantonH / 2;
      addSvgObj(flag, star, cx - cantonW * 0.26, cy, sw, sh);
      addSvgObj(flag, star, cx, cy, sw, sh);
      addSvgObj(flag, star, cx + cantonW * 0.26, cy, sw, sh);
    } else {
      addRandomCharge(flag, pal.metal.rgba, pal.c2.rgba, cantonW / 2, cantonH / 2, cantonH * 0.56, aRatio, false);
    }
  } else if (layout === 8) {
    flag.style_name = 'Hoist Band';
    if (randChance(0.55)) {
      addStripe(flag, pal.metal.rgba);
      addStripe(flag, pal.c1.rgba);
    } else {
      addStripe(flag, pal.c1.rgba);
      addStripe(flag, pal.metal.rgba);
      addStripe(flag, pal.c1.rgba);
    }
    const hoistW = 33.33;
    addRectObj(flag, pal.c2.rgba, hoistW / 2, 50, hoistW, 100, 0);
    if (randChance(0.80)) {
      addRandomCharge(flag, pal.metal.rgba, pal.c2.rgba, hoistW / 2, 50, 32, aRatio, false);
    }
  } else if (layout === 9) {
    flag.style_name = 'Hoist Chevron';
    const pattern = randInt(0, 2);
    if (pattern === 0) {
      addStripe(flag, pal.metal.rgba);
      addStripe(flag, pal.c1.rgba);
    } else if (pattern === 1) {
      addStripe(flag, pal.c1.rgba);
      addStripe(flag, pal.metal.rgba);
      addStripe(flag, pal.c1.rgba);
    } else {
      for (let i = 0; i < 5; i++) {
        addStripe(flag, i % 2 === 0 ? pal.c1.rgba : pal.metal.rgba);
      }
    }
    const triW = 44.0;
    addSvgObj(flag, makeHoistTriangleSvg(pal.c2.rgba), triW / 2, 50, triW, 100);
    if (randChance(0.78)) {
      addRandomCharge(flag, pal.metal.rgba, pal.c2.rgba, triW * 0.34, 50, 27, aRatio, false);
    }
  } else if (layout === 10) {
    flag.style_name = 'Diagonal Bend';
    const slash = randChance(0.65);
    flag.orientation = slash ? 'diagonalb' : 'diagonalt';
    if (randChance(0.70)) {
      const tanzania = randChance(0.50) && pal.c1.family !== HUE.NEUTRAL && pal.c2.family !== HUE.NEUTRAL;
      const charcoal = { r: 0.102, g: 0.102, b: 0.102, a: 1.0 };
      const bendCol = tanzania ? charcoal : pal.c2.rgba;
      if (tanzania) {
        addStripe(flag, pal.c1.rgba);
        addStripe(flag, pal.c2.rgba);
      }
      const angle = slash ? -Math.atan2(1.0, aRatio) : Math.atan2(1.0, aRatio);
      addRectObj(flag, pal.metal.rgba, 50, 50, 145, 29, angle);
      addRectObj(flag, bendCol, 50, 50, 145, 19, angle);
      if (!tanzania && randChance(0.40)) {
        addRandomCharge(flag, pal.metal.rgba, pal.c1.rgba, 18, slash ? 24 : 76, 24, aRatio, false);
      }
    } else {
      addStripe(flag, pal.c1.rgba);
      addStripe(flag, pal.metal.rgba);
      addStripe(flag, pal.c2.rgba);
      if (randChance(0.50)) {
        addRandomCharge(flag, pal.c1.rgba, pal.metal.rgba, 50, 50, 26, aRatio, false);
      }
    }
  } else {
    const sub = randInt(0, 2);
    if (sub === 0) {
      flag.style_name = 'Central Disc';
      const lightField = randChance(0.30);
      flag.base_color = { ...(lightField ? pal.metal.rgba : pal.c1.rgba) };
      const discCol = lightField ? pal.c1.rgba : pal.metal.rgba;
      const cx = randChance(0.35) ? 45 : 50;
      addCircleObj(flag, discCol, cx, 50, 56, aRatio);
      if (randChance(0.60)) {
        const inner = lightField ? pal.metal.rgba : pal.c1.rgba;
        addRandomCharge(flag, inner, discCol, cx, 50, 32, aRatio, false);
      }
    } else if (sub === 1) {
      flag.style_name = 'Heraldic Lozenge';
      addSvgObj(flag, makeDiamondSvg(pal.metal.rgba), 50, 50, 68, 76);
      if (randChance(0.55)) {
        addCircleObj(flag, pal.c2.rgba, 50, 50, 40, aRatio);
        addRandomCharge(flag, pal.metal.rgba, pal.c2.rgba, 50, 50, 22, aRatio, false);
      } else {
        addRandomCharge(flag, pal.c2.rgba, pal.metal.rgba, 50, 50, 34, aRatio, false);
      }
    } else {
      flag.style_name = 'Saltire';
      const angle = Math.atan2(1.0, aRatio);
      if (randChance(0.55)) {
        addRectObj(flag, pal.metal.rgba, 50, 50, 145, 22, angle);
        addRectObj(flag, pal.metal.rgba, 50, 50, 145, 22, -angle);
        addRectObj(flag, pal.c2.rgba, 50, 50, 145, 13, angle);
        addRectObj(flag, pal.c2.rgba, 50, 50, 145, 13, -angle);
      } else {
        addRectObj(flag, pal.metal.rgba, 50, 50, 145, 16, angle);
        addRectObj(flag, pal.metal.rgba, 50, 50, 145, 16, -angle);
      }
      if (randChance(0.35)) {
        addCircleObj(flag, pal.c1.rgba, 50, 50, 36, aRatio);
        addRandomCharge(flag, pal.metal.rgba, pal.c1.rgba, 50, 50, 22, aRatio, false);
      }
    }
  }

  return flag;
}
