/**
 * Flood-IoT - NHẬN DỮ LIỆU ĐO TỪ TRẠM ESP32 VÀ GHI VÀO GOOGLE SHEETS (Google Apps Script Web App)
 *
 * (Đổi bố cục 14/12/2026) Ba trạm nằm trong ba KHỐI NGANG của một tab, giống tab FloodData cũ:
 *     Trạm 1 = cột A-E, Trạm 2 = cột F-J, Trạm 3 = cột K-O.   Mỗi khối 5 cột:
 *     Ngày Đo (dd/MM/yyyy) | Thời Gian Đo (HH:mm:ss) | Khoảng Cách Đo d (m) | Mực Nước Dâng h (m) | Trạng thái
 *   Hàng 1 = tên trạm (gộp ô, có màu), hàng 2 = tiêu đề cột, dữ liệu từ hàng 3, MỚI NHẤT Ở TRÊN CÙNG.
 *   Dòng mới được CHÈN vào đúng khối của trạm bằng "chèn ô, dịch xuống" chỉ trong 5 cột của khối đó,
 *   nên không làm lệch hai khối còn lại.
 *
 * Mực nước dâng h = d_ref - d. Trạm không biết d_ref (chỉ web biết), nên Apps Script TÍNH h LÚC GHI và ghi GIÁ TRỊ (không dùng
 * công thức: chèn ô dịch xuống trong Sheets không cập nhật tham chiếu trong công thức, đã gặp lỗi này khi thử trên Sheet thật).
 * d_ref lấy từ tab "ThamChieu" (ô B2/B3/B4 cho trạm 1/2/3) do người dùng điền; chưa điền thì ô h để trống.
 * Đổi d_ref sau này (hoặc điền d_ref sau khi đã có dữ liệu): chạy tinhLaiMucNuocDang (menu Flood-IoT > Tính lại mực nước dâng)
 * để tính lại h của cả lịch sử. Dòng "Ngoài tầm đo" (d = -1) để trống d và h.
 *
 * Định dạng yêu cầu (POST, Content-Type: application/json) - KHÔNG đổi so với trước, firmware giữ nguyên:
 *   {"station":"station-1","token":"...(tùy chọn)...",
 *    "records":[{"ts":"2026-12-14 16:20:11","age":3,"d":1.23}, ...]}
 *     ts  = thời điểm đo theo đồng hồ ESP32 (giờ Việt Nam). "" nếu ESP32 chưa có giờ thực.
 *     age = số giây từ lúc đo đến lúc gửi. Khi ts rỗng: thời điểm đo = giờ nhận - age.
 *     d   = khoảng cách cảm biến -> mặt nước (m); -1 = ngoài tầm đo (ghi dòng, để trống d và h).
 *
 * Chống ghi trùng: khóa = "trạm | thời điểm đo" (trạm = khối). Chỉ so với DEDUPE_LOOKBACK_ROWS dòng trên cùng của khối.
 * Nhiều trạm ghi cùng lúc: dùng LockService (một yêu cầu ghi tại một thời điểm).
 *
 * Triển khai: xem README.md cùng thư mục. Mỗi lần SỬA mã này phải Deploy > Manage deployments > Edit > New version
 * (URL /exec giữ nguyên) thì bản mới mới có hiệu lực với yêu cầu từ trạm.
 */

// ---------------- CẤU HÌNH ----------------
const SPREADSHEET_ID = '';        // '' = dùng bảng tính đang gắn với script (mở Apps Script từ menu Tiện ích mở rộng của bảng tính)
const SHEET_NAME = 'DuLieuDo';    // tab ghi dữ liệu (tự dựng bố cục nếu tab trống / chưa có)
const REF_SHEET_NAME = 'ThamChieu'; // tab chứa mực tham chiếu d_ref của từng trạm (người dùng điền)
const TOKEN = '';                 // '' = không kiểm tra. Nếu đặt, PHẢI trùng SHEETS_TOKEN trong firmware ESP32
const TIMEZONE = 'Asia/Ho_Chi_Minh';
// Thứ tự = thứ tự khối từ trái sang phải. Mã trạm lấy từ STATION_PATH trong firmware (/Stations/station-1 -> station-1).
const STATIONS = [
  { id: 'station-1', name: 'Trạm 1', color: '#BDD7EE' },
  { id: 'station-2', name: 'Trạm 2', color: '#C6E0B4' },
  { id: 'station-3', name: 'Trạm 3', color: '#F8CBAD' }
];
const DEDUPE_LOOKBACK_ROWS = 3000;
const MAX_RECORDS_PER_REQUEST = 200;   // trạm gửi tối đa 10 bản ghi/lần; giới hạn này chỉ để chặn yêu cầu bất thường
const MAX_FUTURE_MS = 24 * 3600 * 1000; // ts lớn hơn giờ hiện tại quá 24 h coi là đồng hồ ESP32 sai -> dùng age thay thế

const BLOCK_HEADERS = ['Ngày Đo', 'Thời Gian Đo', 'Khoảng Cách Đo d', 'Mực Nước Dâng h', 'Trạng thái'];
const BLOCK_COLS = BLOCK_HEADERS.length;   // 5
const BLOCK_FORMATS = ['@', '@', '0.00', '0.00', '@'];   // ngày, giờ, trạng thái = văn bản (giữ nguyên chuỗi để chống trùng); d, h = số
const HEADER_ROWS = 2;
const FIRST_DATA_ROW = HEADER_ROWS + 1;    // 3
const COL_D = 2, COL_H = 3, COL_STATUS = 4;  // vị trí (từ 0) trong khối
const STATUS_OK = 'Hợp lệ';
const STATUS_OUT = 'Ngoài tầm đo';
const TS_REGEX = /^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$/;
const STATION_REGEX = /^[A-Za-z0-9_-]{1,32}$/;

// ---------------- ĐIỂM VÀO ----------------
function doPost(e) {
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(25000)) return reply_({ ok: false, error: 'busy' });   // hiếm: nhiều yêu cầu cùng lúc; trạm sẽ gửi lại
  try {
    const body = JSON.parse(e && e.postData && e.postData.contents ? e.postData.contents : '{}');
    if (TOKEN && body.token !== TOKEN) return reply_({ ok: false, error: 'token' });

    const station = String(body.station || '').trim();
    if (!STATION_REGEX.test(station)) return reply_({ ok: false, error: 'station' });
    const idx = stationIndex_(station);
    if (idx < 0) return reply_({ ok: false, error: 'unknown-station' });   // không có khối cho trạm này: thêm vào STATIONS
    const records = Array.isArray(body.records) ? body.records.slice(0, MAX_RECORDS_PER_REQUEST) : [];

    const sheet = getSheet_();
    const c0 = blockCol_(idx);
    const ref = readRef_(idx);                            // d_ref để tính h = d_ref - d (null = chưa điền -> h trống)
    const existing = readBlockTimes_(sheet, c0);          // thời điểm đo của các dòng trên cùng của khối (mới -> cũ)
    const seen = new Set(existing.filter(function (t) { return t !== null; }));
    const nowMs = Date.now();
    const maxTs = fmt_(nowMs + MAX_FUTURE_MS);

    const fresh = [];
    let duplicates = 0, invalid = 0;
    records.forEach(function (rec) {
      const ts = measuredTime_(rec, nowMs, maxTs);
      if (!ts) { invalid++; return; }
      if (seen.has(ts)) { duplicates++; return; }
      seen.add(ts);
      const d = Number(rec.d);
      const valid = isFinite(d) && d >= 0;
      fresh.push({ ts: ts, d: valid ? d : '', h: valid ? riseOf_(ref, d) : '', status: valid ? STATUS_OK : STATUS_OUT });
    });

    if (fresh.length > 0) insertRecords_(sheet, idx, c0, existing, fresh);
    return reply_({ ok: true, added: fresh.length, duplicates: duplicates, invalid: invalid });
  } catch (err) {
    console.error(err);
    return reply_({ ok: false, error: String(err) });
  } finally {
    lock.releaseLock();
  }
}

// Mở URL /exec bằng trình duyệt (cửa sổ ẩn danh) để kiểm tra: phải thấy JSON {"ok":true,...}, KHÔNG phải trang đăng nhập Google.
function doGet() {
  const sheet = getSheet_();
  const counts = {};
  STATIONS.forEach(function (st, i) { counts[st.id] = countBlockRows_(sheet, blockCol_(i)); });
  return reply_({ ok: true, service: 'Flood-IoT Sheets', sheet: SHEET_NAME, rows: counts, time: fmt_(Date.now()) });
}

// ---------------- HÀM PHỤ ----------------
function reply_(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj)).setMimeType(ContentService.MimeType.JSON);
}

function fmt_(ms) {
  return Utilities.formatDate(new Date(ms), TIMEZONE, 'yyyy-MM-dd HH:mm:ss');
}

function stationIndex_(station) {
  for (let i = 0; i < STATIONS.length; i++) if (STATIONS[i].id === station) return i;
  return -1;
}

function blockCol_(idx) { return 1 + idx * BLOCK_COLS; }   // cột bắt đầu (1-based) của khối thứ idx

// Thời điểm đo dạng "yyyy-MM-dd HH:mm:ss" (giờ VN): ưu tiên ts của ESP32; không có/không hợp lý thì = giờ nhận - age.
function measuredTime_(rec, nowMs, maxTs) {
  const ts = rec && rec.ts ? String(rec.ts).trim() : '';
  if (TS_REGEX.test(ts) && ts <= maxTs) return ts;   // chuỗi cùng định dạng so sánh được theo thứ tự thời gian
  const age = Number(rec && rec.age);
  if (isFinite(age) && age >= 0 && age < 366 * 86400) return fmt_(nowMs - age * 1000);
  return null;
}

function dateText_(ts) { return ts.slice(8, 10) + '/' + ts.slice(5, 7) + '/' + ts.slice(0, 4); }   // yyyy-MM-dd -> dd/MM/yyyy
function timeText_(ts) { return ts.slice(11, 19); }

// "14/12/2026" + "16:06:48" -> "2026-12-14 16:06:48"; không đọc được -> null
function parseBlockTime_(dt, tm) {
  const m = /^(\d{2})\/(\d{2})\/(\d{4})$/.exec(dt);
  if (!m || !/^\d{2}:\d{2}:\d{2}$/.test(tm)) return null;
  return m[3] + '-' + m[2] + '-' + m[1] + ' ' + tm;
}

// d_ref (m) của trạm idx từ tab ThamChieu (ô B2, B3, ...); null nếu chưa điền / không phải số.
function readRef_(idx) {
  const rs = openBook_().getSheetByName(REF_SHEET_NAME);
  if (!rs) return null;
  const v = rs.getRange(idx + 2, 2).getValue();
  return (typeof v === 'number' && isFinite(v)) ? v : null;
}

function riseOf_(ref, d) { return (ref !== null && typeof d === 'number' && isFinite(d)) ? Math.round((ref - d) * 1000) / 1000 : ''; }

// ---------------- BỐ CỤC TAB ----------------
function openBook_() {
  return SPREADSHEET_ID ? SpreadsheetApp.openById(SPREADSHEET_ID) : SpreadsheetApp.getActiveSpreadsheet();
}

function getSheet_() {
  const ss = openBook_();
  let sheet = ss.getSheetByName(SHEET_NAME);
  if (!sheet) sheet = ss.insertSheet(SHEET_NAME);
  if (sheet.getLastRow() === 0) buildLayout_(sheet);
  else if (String(sheet.getRange(1, 1).getValue()) !== STATIONS[0].name || String(sheet.getRange(2, 1).getValue()) !== BLOCK_HEADERS[0]) {
    throw new Error('Tab "' + SHEET_NAME + '" không đúng bố cục 3 khối (A1 phải là "' + STATIONS[0].name + '", A2 là "' + BLOCK_HEADERS[0] + '"). Đổi SHEET_NAME hoặc dựng lại tab.');
  }
  ensureRefSheet_(ss);
  return sheet;
}

// Dựng hàng 1-2 và định dạng cột cho tab trống (giống tab FloodData: ô gộp, màu theo trạm, căn giữa, viền).
function buildLayout_(sheet) {
  const total = STATIONS.length * BLOCK_COLS;
  if (sheet.getMaxColumns() < total) sheet.insertColumnsAfter(sheet.getMaxColumns(), total - sheet.getMaxColumns());
  const dataRows = Math.max(1, sheet.getMaxRows() - HEADER_ROWS);
  sheet.setFrozenRows(HEADER_ROWS);
  STATIONS.forEach(function (st, i) {
    const c0 = blockCol_(i);
    sheet.getRange(1, c0, 1, BLOCK_COLS).merge().setValue(st.name);
    sheet.getRange(2, c0, 1, BLOCK_COLS).setValues([BLOCK_HEADERS]);
    sheet.getRange(1, c0, HEADER_ROWS, BLOCK_COLS)
      .setBackground(st.color).setFontWeight('bold').setHorizontalAlignment('center')
      .setBorder(true, true, true, true, true, true);
    for (let k = 0; k < BLOCK_COLS; k++) {
      sheet.getRange(FIRST_DATA_ROW, c0 + k, dataRows, 1).setNumberFormat(BLOCK_FORMATS[k]).setHorizontalAlignment('center');
      sheet.setColumnWidth(c0 + k, k === COL_STATUS ? 110 : 130);
    }
  });
}

// Tab ThamChieu: B2/B3/B4 = d_ref của trạm 1/2/3 (khoảng cách cảm biến -> mặt nước ở mực tham chiếu, m). Để trống = chưa biết.
function ensureRefSheet_(ss) {
  if (ss.getSheetByName(REF_SHEET_NAME)) return;
  const ref = ss.insertSheet(REF_SHEET_NAME);
  const rows = [['Mã trạm', 'Mực tham chiếu d_ref (m)', 'Ghi chú']];
  STATIONS.forEach(function (st) { rows.push([st.id, '', st.name + ': điền đúng "Mực nước tham chiếu" đang đặt trên web (m). h = d_ref - d, tính lúc ghi']); });
  ref.getRange(1, 1, rows.length, 3).setValues(rows);
  ref.getRange(1, 1, 1, 3).setFontWeight('bold');
  ref.getRange(2, 2, STATIONS.length, 1).setNumberFormat('0.00').setBackground('#FFF2CC');
  ref.setColumnWidth(1, 100); ref.setColumnWidth(2, 190); ref.setColumnWidth(3, 480);
  ref.setFrozenRows(1);
}

// ---------------- ĐỌC / GHI KHỐI ----------------
// Thời điểm đo ("yyyy-MM-dd HH:mm:ss" hoặc null nếu ô không đọc được) của các dòng liên tiếp từ hàng 3 trở xuống, tối đa DEDUPE_LOOKBACK_ROWS.
function readBlockTimes_(sheet, c0) {
  const n = Math.min(DEDUPE_LOOKBACK_ROWS, Math.max(0, sheet.getMaxRows() - FIRST_DATA_ROW + 1));
  const out = [];
  if (n < 1) return out;
  const vals = sheet.getRange(FIRST_DATA_ROW, c0, n, 2).getDisplayValues();
  for (let i = 0; i < n; i++) {
    const dt = String(vals[i][0]).trim(), tm = String(vals[i][1]).trim();
    if (!dt && !tm) break;                 // hết dữ liệu liên tục của khối
    out.push(parseBlockTime_(dt, tm));
  }
  return out;
}

function countBlockRows_(sheet, c0) {
  const n = Math.max(0, sheet.getMaxRows() - HEADER_ROWS);
  if (n < 1) return 0;
  const vals = sheet.getRange(FIRST_DATA_ROW, c0, n, 1).getValues();
  let c = 0;
  for (let i = 0; i < vals.length; i++) if (String(vals[i][0]).trim() !== '') c++;
  return c;
}

// Chèn các dòng `fresh` (đã sắp mới -> cũ) vào khối: mỗi dòng đứng trước dòng đầu tiên CŨ HƠN nó (thường là hàng 3, trên cùng).
// Chỉ dịch xuống các ô trong 5 cột của khối, các khối khác không đổi.
function insertRecords_(sheet, idx, c0, existing, fresh) {
  fresh.sort(function (a, b) { return a.ts < b.ts ? 1 : (a.ts > b.ts ? -1 : 0); });
  const groups = [];
  fresh.forEach(function (rec) {
    let p = existing.length;                                  // mặc định: sau các dòng đã đọc
    for (let i = 0; i < existing.length; i++) {
      if (existing[i] !== null && existing[i] < rec.ts) { p = i; break; }
    }
    const g = groups.length ? groups[groups.length - 1] : null;
    if (g && g.p === p) g.recs.push(rec); else groups.push({ p: p, recs: [rec] });
  });

  const need = Math.max(sheet.getLastRow(), HEADER_ROWS) + fresh.length;   // cột bị dịch xuống tối đa `fresh.length` hàng
  if (need > sheet.getMaxRows()) sheet.insertRowsAfter(sheet.getMaxRows(), need - sheet.getMaxRows() + 1000);

  for (let gi = groups.length - 1; gi >= 0; gi--) {         // từ vị trí thấp nhất lên để vị trí các nhóm trên không đổi
    const g = groups[gi];
    const n = g.recs.length;
    const r0 = FIRST_DATA_ROW + g.p;
    const rng = sheet.getRange(r0, c0, n, BLOCK_COLS);
    rng.insertCells(SpreadsheetApp.Dimension.ROWS);
    rng.setNumberFormats(g.recs.map(function () { return BLOCK_FORMATS.slice(); }));
    rng.setHorizontalAlignment('center');
    rng.setValues(g.recs.map(function (r) { return [dateText_(r.ts), timeText_(r.ts), r.d, r.h, r.status]; }));
  }
}

// ---------------- TÍNH LẠI MỰC NƯỚC DÂNG CHO CẢ LỊCH SỬ ----------------
// Chạy sau khi điền / đổi d_ref trong tab ThamChieu: ghi lại cột h của mọi dòng theo h = d_ref - d (giá trị, 3 chữ số thập phân).
// Trạm chưa có d_ref (ô trống) bị bỏ qua, không xóa h cũ. Dòng ngoài tầm đo (d trống) giữ h trống.
function tinhLaiMucNuocDang() {
  const lock = LockService.getScriptLock();
  lock.waitLock(25000);
  try {
    const sheet = getSheet_();
    const maxRows = sheet.getMaxRows();
    const n = Math.max(0, maxRows - HEADER_ROWS);
    const report = [];
    STATIONS.forEach(function (st, idx) {
      const ref = readRef_(idx);
      if (ref === null) { report.push(st.id + ': chua dien d_ref (ThamChieu!B' + (idx + 2) + ') -> bo qua'); return; }
      if (n < 1) return;
      const c0 = blockCol_(idx);
      const dates = sheet.getRange(FIRST_DATA_ROW, c0, n, 1).getValues();
      const ds = sheet.getRange(FIRST_DATA_ROW, c0 + COL_D, n, 1).getValues();
      const hs = [];
      let rows = 0;
      for (let i = 0; i < n; i++) {
        if (String(dates[i][0]).trim() === '') break;      // hết dữ liệu liên tục của khối
        hs.push([riseOf_(ref, ds[i][0])]);
        rows++;
      }
      if (rows > 0) sheet.getRange(FIRST_DATA_ROW, c0 + COL_H, rows, 1).setValues(hs);
      report.push(st.id + ': d_ref = ' + ref + ', da tinh lai ' + rows + ' dong');
    });
    console.log(report.join(' | '));
    return report;
  } finally {
    lock.releaseLock();
  }
}

// Thêm menu "Flood-IoT" trong Sheet (tự chạy khi mở bảng tính; không cần cấp quyền riêng).
function onOpen() {
  SpreadsheetApp.getUi().createMenu('Flood-IoT').addItem('Tính lại mực nước dâng (theo ThamChieu)', 'tinhLaiMucNuocDang').addToUi();
}

// ---------------- CHẠY TAY TRONG TRÌNH SOẠN THẢO (cấp quyền lần đầu + thử, TỰ DỌN) ----------------
// Chọn hàm thuNghiem > Run: lần đầu Google sẽ hỏi cấp quyền. Hàm ghi 2 dòng thử vào khối Trạm 1 (d = 1.23), thử gửi trùng,
// kiểm tra thứ tự / vị trí các dòng sau khi chèn ô dịch xuống và giá trị h, rồi XÓA 2 dòng thử (chỉ trong khối Trạm 1).
// Xem kết quả ở Execution log: phải có "CHONG TRUNG: DAT", "DICH O: DAT", "MUC NUOC DANG: DAT", "Da xoa 2 dong thu".
function thuNghiem() {
  const st = STATIONS[0];
  const base = Date.now();
  const tsA = fmt_(base).slice(0, 16) + ':00';
  const tsB = fmt_(base + 30000).slice(0, 16) + ':30';
  const send = function (ts) {
    return JSON.parse(doPost({ postData: { contents: JSON.stringify({ station: st.id, token: TOKEN, records: [{ ts: ts, age: 0, d: 1.23 }] }) } }).getContent());
  };
  const r1 = send(tsA), r2 = send(tsB), r3 = send(tsA);
  console.log('Gui A: ' + JSON.stringify(r1) + ' | Gui B (moi hon): ' + JSON.stringify(r2) + ' | Gui lai A: ' + JSON.stringify(r3));
  console.log(r1.added === 1 && r2.added === 1 && r3.duplicates === 1 && r3.added === 0 ? 'CHONG TRUNG: DAT' : 'CHONG TRUNG: CHUA DAT (xem dong tren; neu A/B trung dung thoi diem voi du lieu that thi chay lai)');

  const lock = LockService.getScriptLock();
  lock.waitLock(25000);
  try {
    const sheet = getSheet_();
    const c0 = blockCol_(0);
    const ref = readRef_(0);
    const expectH = riseOf_(ref, 1.23);
    // B (mới hơn) phải đứng trên A; mỗi dòng phải còn đủ ngày / giờ / d / h / trạng thái đúng hàng của nó (không bị lệch cột).
    const times = readBlockTimes_(sheet, c0);
    const iB = times.indexOf(tsB), iA = times.indexOf(tsA);
    let okShift = iB >= 0 && iA >= 0 && iB < iA;
    let okH = true;
    const rows = [];
    [[tsA, iA], [tsB, iB]].forEach(function (x) {
      if (x[1] < 0) return;
      const r = FIRST_DATA_ROW + x[1];
      const v = sheet.getRange(r, c0, 1, BLOCK_COLS).getValues()[0];
      const d = sheet.getRange(r, c0, 1, BLOCK_COLS).getDisplayValues()[0];
      if (!(d[0] === dateText_(x[0]) && d[1] === timeText_(x[0]) && Number(v[COL_D]) === 1.23 && v[COL_STATUS] === STATUS_OK)) okShift = false;
      if (v[COL_H] !== expectH) okH = false;
      rows.push(r);
      console.log('Hang ' + r + ': ' + d.join(' | '));
    });
    console.log(okShift ? 'DICH O: DAT (B tren A, moi dong du 5 cot dung hang)' : 'DICH O: SAI (thu tu hoac du lieu cac cot bi lech!)');
    console.log(okH ? 'MUC NUOC DANG: DAT (h = ' + (expectH === '' ? 'trong vi ThamChieu!B2 chua dien' : expectH) + ')' : 'MUC NUOC DANG: SAI');
    rows.sort(function (a, b) { return b - a; });       // xóa từ dưới lên
    rows.forEach(function (r) { sheet.getRange(r, c0, 1, BLOCK_COLS).deleteCells(SpreadsheetApp.Dimension.ROWS); });
    console.log('Da xoa ' + rows.length + ' dong thu khoi khoi Tram 1.');
  } finally {
    lock.releaseLock();
  }
}
