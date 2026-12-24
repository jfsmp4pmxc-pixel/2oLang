R"2o(
// ===== chuyển giá trị thành chuỗi =====

// ghi v với ít nhất wd chữ số thập phân vào buf+pos, trả vị trí mới
define rt_putn(buf, pos, v, wd) {
    n = 1
    t = v
    while (t >= 10) {
        t = t / 10
        n = n + 1
    }
    z = 0
    if (wd > n) { z = wd - n }
    i = 0
    while (i < z) {
        rt_store8(buf + pos + i, 48)
        i = i + 1
    }
    i = n - 1
    while (i >= 0) {
        rt_store8(buf + pos + z + i, 48 + v % 10)
        v = v / 10
        i = i - 1
    }
    return pos + z + n
}

define rt_itoa(x) {
    neg = 0
    if (x < 0) {
        neg = 1
        x = 0 - x
    }
    n = 1
    t = x
    while (t >= 10) {
        t = t / 10
        n = n + 1
    }
    s = rt_strnew(n + neg)
    d = rt_sdata(s)
    if (neg == 1) { rt_store8(d, 45) }
    rt_putn(d, neg, x, 0)
    return s
}

// Định dạng số thực dương < 1e15 nằm ở ô 8 với nfrac chữ số thập phân (làm tròn, bỏ số 0 thừa)
define rt_ffmt(neg, nfrac) {
    rt_copy8(rt_cell(14), rt_cell(8))
    rt_fround(rt_cell(15), rt_cell(14), 1)
    rt_i2f(rt_cell(12), 10)
    rt_i2f(rt_cell(13), 1000000000)
    rt_fop(3, rt_cell(17), rt_cell(15), rt_cell(13))
    rt_fround(rt_cell(17), rt_cell(17), 1)
    hi = rt_f2i(rt_cell(17))
    rt_fop(2, rt_cell(18), rt_cell(17), rt_cell(13))
    rt_fop(1, rt_cell(18), rt_cell(15), rt_cell(18))
    lo = rt_f2i(rt_cell(18))
    buf = rt_alloc(64)
    rt_store8(buf, 48)
    pos = 1
    if (hi > 0) {
        pos = rt_putn(buf, pos, hi, 0)
        pos = rt_putn(buf, pos, lo, 9)
    } else {
        pos = rt_putn(buf, pos, lo, 0)
    }
    ni = pos - 1
    rt_fop(1, rt_cell(19), rt_cell(14), rt_cell(15))
    k = 0
    while (k <= nfrac) {
        rt_fop(2, rt_cell(19), rt_cell(19), rt_cell(12))
        rt_fround(rt_cell(20), rt_cell(19), 1)
        dg = rt_f2i(rt_cell(20))
        if (dg > 9) { dg = 9 }
        if (dg < 0) { dg = 0 }
        rt_store8(buf + pos + k, 48 + dg)
        rt_fop(1, rt_cell(19), rt_cell(19), rt_cell(20))
        k = k + 1
    }
    look = 1 + ni + nfrac
    if (rt_load8(buf + look) >= 53) {
        j = look - 1
        going = 1
        while (j >= 0 and going == 1) {
            c = rt_load8(buf + j)
            if (c == 57) {
                rt_store8(buf + j, 48)
                j = j - 1
            } else {
                rt_store8(buf + j, c + 1)
                going = 0
            }
        }
    }
    s0 = 1
    if (rt_load8(buf) == 49) { s0 = 0 }
    nf = nfrac
    while (nf > 0 and rt_load8(buf + ni + nf) == 48) { nf = nf - 1 }
    fc = nf
    if (fc == 0) { fc = 1 }
    total = neg + (ni + 1 - s0) + 1 + fc
    s = rt_strnew(total)
    d = rt_sdata(s)
    q = 0
    if (neg == 1) {
        rt_store8(d, 45)
        q = 1
    }
    rt_memcpy(d + q, buf + s0, ni + 1 - s0)
    q = q + ni + 1 - s0
    rt_store8(d + q, 46)
    q = q + 1
    if (nf == 0) {
        rt_store8(d + q, 48)
    } else {
        rt_memcpy(d + q, buf + 1 + ni, nf)
    }
    return s
}

define rt_ftoa(v) {
    rt_copy8(rt_cell(8), v + 8)
    if (rt_fcmp(rt_cell(8), rt_cell(8)) == 3) { return rt_cs("nan") }
    neg = 0
    if (rt_fcmp(rt_cell(8), rt_cell(11)) == 1) {
        neg = 1
        rt_fop(1, rt_cell(8), rt_cell(11), rt_cell(8))
    }
    rt_i2f(rt_cell(21), 100000)
    rt_fop(2, rt_cell(21), rt_cell(21), rt_cell(21))
    rt_i2f(rt_cell(22), 100000)
    rt_fop(2, rt_cell(21), rt_cell(21), rt_cell(22))
    rt_i2f(rt_cell(23), 1000000)
    rt_i2f(rt_cell(24), 1)
    rt_fop(3, rt_cell(23), rt_cell(24), rt_cell(23))
    big = 0
    if (rt_fcmp(rt_cell(8), rt_cell(21)) == 2 or rt_fcmp(rt_cell(8), rt_cell(21)) == 0) { big = 1 }
    small = 0
    if (rt_fcmp(rt_cell(8), rt_cell(11)) == 2 and rt_fcmp(rt_cell(8), rt_cell(23)) == 1) { small = 1 }
    if (big == 0 and small == 0) { return rt_ffmt(neg, 15) }
    rt_i2f(rt_cell(12), 10)
    e = 0
    if (big == 1) {
        while (rt_fcmp(rt_cell(8), rt_cell(12)) != 1 and e < 400) {
            rt_fop(3, rt_cell(8), rt_cell(8), rt_cell(12))
            e = e + 1
        }
        if (e >= 400) {
            if (neg == 1) { return rt_cs("-inf") }
            return rt_cs("inf")
        }
    } else {
        while (rt_fcmp(rt_cell(8), rt_cell(24)) == 1 and e < 400) {
            rt_fop(2, rt_cell(8), rt_cell(8), rt_cell(12))
            e = e + 1
        }
    }
    m = rt_ffmt(neg, 9)
    if (big == 1) { m = rt_scat(m, rt_cs("e+")) }
    else { m = rt_scat(m, rt_cs("e-")) }
    return rt_scat(m, rt_itoa(e))
}

define rt_tostr(v) {
    t = rt_type(v)
    if (t == 0) { return rt_cs("nil") }
    if (t == 1) { return rt_itoa((v - 1) / 2) }
    if (t == 2) { return rt_ftoa(v) }
    if (t == 3) { return v }
    if (t == 5) {
        if (v == 4) { return rt_cs("true") }
        return rt_cs("false")
    }
    if (t == 6) { return rt_cs("<object>") }
    w = rt_wordsize()
    n = rt_load(v + w)
    items = rt_load(v + 3 * w)
    r = rt_cs("[")
    i = 0
    while (i < n) {
        if (i > 0) { r = rt_scat(r, rt_cs(", ")) }
        r = rt_scat(r, rt_tostr(rt_load(items + i * w)))
        i = i + 1
    }
    return rt_scat(r, rt_cs("]"))
}

// ===== độ dài, chỉ số, drive =====
define rt_clen(b) {
    if (b < 128) { return 1 }
    if (b < 224) { return 2 }
    if (b < 240) { return 3 }
    return 4
}

define rt_nchars(s) {
    d = rt_sdata(s)
    n = rt_slen(s)
    i = 0
    c = 0
    while (i < n) {
        i = i + rt_clen(rt_load8(d + i))
        c = c + 1
    }
    return c
}

define rt_len(v) {
    t = rt_type(v)
    if (t == 3) { return rt_nchars(v) * 2 + 1 }
    if (t == 4) { return rt_load(v + rt_wordsize()) * 2 + 1 }
    if (t == 0) { return 1 }
    return rt_nchars(rt_tostr(v)) * 2 + 1
}

define rt_element(v) {
    if (rt_type(v) == 4) { return rt_load(v + rt_wordsize()) * 2 + 1 }
    return rt_len(v)
}

define rt_drive_new() {
    w = rt_wordsize()
    p = rt_alloc(4 * w)
    rt_store(p, 3)
    rt_store(p + w, 0)
    rt_store(p + 2 * w, 4)
    rt_store(p + 3 * w, rt_alloc(4 * w))
    return p
}

define rt_check_drive(d) {
    if (rt_type(d) != 4) { rt_die("lỗi: giá trị này không phải là drive") }
    return 0
}

define rt_drive_push(d, v) {
    rt_check_drive(d)
    w = rt_wordsize()
    n = rt_load(d + w)
    cap = rt_load(d + 2 * w)
    items = rt_load(d + 3 * w)
    if (n == cap) {
        cap = cap * 2
        ni = rt_alloc(cap * w)
        rt_memcpy(ni, items, n * w)
        items = ni
        rt_store(d + 2 * w, cap)
        rt_store(d + 3 * w, items)
    }
    rt_store(items + n * w, v)
    rt_store(d + w, n + 1)
    return d
}

// chỉ số tính từ 1
define rt_drive_add(d, v, pos) {
    rt_check_drive(d)
    w = rt_wordsize()
    n = rt_load(d + w)
    p = n + 1
    if (pos != 0) {
        if (rt_type(pos) != 1) { rt_die("lỗi: vị trí chèn vào drive phải là số nguyên") }
        p = (pos - 1) / 2
    }
    if (p < 1 or p > n + 1) { rt_die("lỗi: vị trí chèn vào drive nằm ngoài phạm vi") }
    rt_drive_push(d, v)
    items = rt_load(d + 3 * w)
    i = n
    while (i > p - 1) {
        rt_store(items + i * w, rt_load(items + (i - 1) * w))
        i = i - 1
    }
    rt_store(items + (p - 1) * w, v)
    return d
}

define rt_drive_rm(d, x) {
    rt_check_drive(d)
    w = rt_wordsize()
    n = rt_load(d + w)
    items = rt_load(d + 3 * w)
    idx = 0 - 1
    if (rt_type(x) == 1) {
        idx = (x - 1) / 2 - 1
        if (idx < 0 or idx >= n) { rt_die("lỗi: số thứ tự phần tử cần xoá nằm ngoài drive") }
    } else {
        i = 0
        while (i < n and idx < 0) {
            if (rt_compare(rt_load(items + i * w), x) == 0) { idx = i }
            i = i + 1
        }
    }
    if (idx >= 0) {
        i = idx
        while (i < n - 1) {
            rt_store(items + i * w, rt_load(items + (i + 1) * w))
            i = i + 1
        }
        rt_store(d + w, n - 1)
    }
    return d
}

define rt_index(d, k) {
    t = rt_type(d)
    if (rt_type(k) != 1) { rt_die("lỗi: chỉ số phải là số nguyên") }
    i = (k - 1) / 2
    w = rt_wordsize()
    if (t == 4) {
        if (i < 1 or i > rt_load(d + w)) { rt_die("lỗi: chỉ số nằm ngoài phạm vi drive") }
        return rt_load(rt_load(d + 3 * w) + (i - 1) * w)
    }
    if (t == 3) {
        if (i < 1) { rt_die("lỗi: chỉ số nằm ngoài phạm vi chuỗi") }
        da = rt_sdata(d)
        n = rt_slen(d)
        p = 0
        j = i - 1
        while (j > 0 and p < n) {
            p = p + rt_clen(rt_load8(da + p))
            j = j - 1
        }
        if (p >= n) { rt_die("lỗi: chỉ số nằm ngoài phạm vi chuỗi") }
        cl = rt_clen(rt_load8(da + p))
        if (p + cl > n) { cl = n - p }
        r = rt_strnew(cl)
        rt_memcpy(rt_sdata(r), da + p, cl)
        return r
    }
    rt_die("lỗi: chỉ truy xuất phần tử [ ] cho drive hoặc chuỗi")
    return 0
}

define rt_setindex(d, k, v) {
    rt_check_drive(d)
    if (rt_type(k) != 1) { rt_die("lỗi: chỉ số phải là số nguyên") }
    i = (k - 1) / 2
    w = rt_wordsize()
    n = rt_load(d + w)
    if (i == n + 1) {
        rt_drive_push(d, v)
        return v
    }
    if (i < 1 or i > n) { rt_die("lỗi: chỉ số nằm ngoài phạm vi drive") }
    rt_store(rt_load(d + 3 * w) + (i - 1) * w, v)
    return v
}

// ===== xuất / nhập =====
define rt_isatty() {
    c = rt_load(rt_cell(3))
    if (c == 0) {
        buf = rt_alloc(128)
        r = rt_sys(rt_sysno(3), 1, rt_const(0), buf)
        c = 2
        if (r == 0) { c = 1 }
        rt_store(rt_cell(3), c)
    }
    return c == 1
}

define rt_msg(v, c) {
    s = rt_tostr(v)
    col = 0
    if (c != 1) { col = rt_isatty() }
    if (col == 1) {
        rt_out("\x1b[", 2)
        n = rt_itoa((c - 1) / 2)
        rt_out(rt_sdata(n), rt_slen(n))
        rt_out("m", 1)
    }
    rt_out(rt_sdata(s), rt_slen(s))
    if (col == 1) { rt_out("\x1b[0m", 4) }
    return 0
}

define rt_input_line() {
    buf = rt_alloc(4096)
    n = 0
    going = 1
    any = 0
    while (going == 1 and n < 4095) {
        r = rt_sys(rt_sysno(0), 0, buf + n, 1)
        if (r <= 0) { going = 0 }
        else {
            any = 1
            if (rt_load8(buf + n) == 10) { going = 0 }
            else { n = n + 1 }
        }
    }
    if (any == 0) { return 0 }
    if (n > 0) {
        if (rt_load8(buf + n - 1) == 13) { n = n - 1 }
    }
    s = rt_strnew(n)
    rt_memcpy(rt_sdata(s), buf, n)
    return s
}

define rt_input_match(v) {
    return rt_bool(rt_compare(rt_input_line(), rt_tostr(v)) == 0)
}

// so một dòng đã đọc sẵn với v (dùng cho chuỗi if / else if toàn input "...": chỉ đọc một dòng cho cả chuỗi)
define rt_input_cmp(line, v) {
    return rt_bool(rt_compare(line, rt_tostr(v)) == 0)
}

// đọc một phím (hoặc tổ hợp phím) và so với dãy byte mong đợi
define rt_input_key(seq) {
    old = rt_alloc(128)
    cur = rt_alloc(128)
    got = rt_alloc(16)
    tty = rt_sys(rt_sysno(3), 0, rt_const(0), old)
    if (tty == 0) {
        rt_memcpy(cur, old, 128)
        lf = rt_load32(cur + rt_const(3))
        rt_store32(cur + rt_const(3), rt_and(lf, rt_xor(rt_const(2), 4294967295)))
        rt_store32(cur, rt_and(rt_load32(cur), rt_xor(rt_const(6), 4294967295)))
        rt_store8(cur + rt_const(4), 1)
        rt_store8(cur + rt_const(5), 0)
        rt_sys(rt_sysno(3), 0, rt_const(1), cur)
    }
    n = rt_sys(rt_sysno(0), 0, got, 1)
    if (n == 1) {
        m = 0
        if (tty == 0) {
            rt_store8(cur + rt_const(4), 0)
            rt_store8(cur + rt_const(5), 1)
            rt_sys(rt_sysno(3), 0, rt_const(1), cur)
            m = rt_sys(rt_sysno(0), 0, got + 1, 7)
        } else {
            if (rt_slen(seq) > 1) { m = rt_sys(rt_sysno(0), 0, got + 1, rt_slen(seq) - 1) }
        }
        if (m > 0) { n = n + m }
    }
    if (tty == 0) { rt_sys(rt_sysno(3), 0, rt_const(1), old) }
    ok = 0
    if (n == rt_slen(seq)) {
        ok = 1
        i = 0
        while (i < n) {
            if (rt_load8(got + i) != rt_load8(rt_sdata(seq) + i)) { ok = 0 }
            i = i + 1
        }
    }
    return rt_bool(ok)
}

// ===== số ngẫu nhiên =====
define rt_rand31() {
    s = rt_load(rt_cell(2))
    if (s == 0) {
        s = rt_rdtsc()
        if (s == 0) { s = 88172645 }
    }
    s = rt_xor(s, rt_and(rt_shl(s, 13), 4294967295))
    s = rt_xor(s, rt_shr(s, 17))
    s = rt_xor(s, rt_and(rt_shl(s, 5), 4294967295))
    rt_store(rt_cell(2), s)
    return rt_shr(s, 1)
}

define rt_random(a, b) {
    if (rt_type(a) != 1 or rt_type(b) != 1) { rt_die("lỗi: random(a to b) cần hai số nguyên") }
    x = (a - 1) / 2
    y = (b - 1) / 2
    if (x > y) {
        t = x
        x = y
        y = t
    }
    return rt_mkint(x + rt_rand31() % (y - x + 1))
}

define rt_random0() {
    rt_i2f(rt_cell(8), rt_rand31())
    rt_i2f(rt_cell(9), 1073741824)
    rt_i2f(rt_cell(12), 2)
    rt_fop(2, rt_cell(9), rt_cell(9), rt_cell(12))
    rt_fop(3, rt_cell(10), rt_cell(8), rt_cell(9))
    return rt_mkf(rt_cell(10))
}
// ===== console: nhật ký đầu ra, lệnh system.* =====
// Ô 4: con trỏ bộ đệm nhật ký (0 nếu chưa cấp), ô 5: số byte trong nhật ký, ô 6: bản lưu (chuỗi) hoặc 0,
// ô 25/26: kết quả truy vấn vị trí con trỏ (y, x).
// Mọi thứ chương trình in qua msg đều được ghi vào nhật ký; save/load làm việc trên nhật ký đó
// (terminal không cho đọc lại nội dung màn hình).

// ghi ra màn hình và ghi vào nhật ký (giữ tối đa 1 MB gần nhất)
define rt_out(p, n) {
    rt_write(1, p, n)
    cap = 1048576
    buf = rt_load(rt_cell(4))
    if (buf == 0) {
        buf = rt_alloc(cap)
        rt_store(rt_cell(4), buf)
        rt_store(rt_cell(5), 0)
    }
    if (n > cap / 2) {
        skip = n - cap / 2
        p = p + skip
        n = n - skip
    }
    ln = rt_load(rt_cell(5))
    if (ln + n > cap) {
        drop = cap / 2
        rt_memcpy(buf, buf + drop, ln - drop)
        ln = ln - drop
    }
    rt_memcpy(buf + ln, p, n)
    rt_store(rt_cell(5), ln + n)
    return 0
}

define rt_con_clear() {
    if (rt_isatty() == 1) { rt_write(1, "\x1b[H\x1b[2J\x1b[3J", 11) }
    rt_store(rt_cell(5), 0)
    return 0
}

define rt_con_save() {
    n = rt_load(rt_cell(5))
    s = rt_strnew(n)
    if (n > 0) { rt_memcpy(rt_sdata(s), rt_load(rt_cell(4)), n) }
    rt_store(rt_cell(6), s)
    return 0
}

define rt_con_load() {
    s = rt_load(rt_cell(6))
    if (s != 0) { rt_out(rt_sdata(s), rt_slen(s)) }
    return 0
}

// hỏi terminal vị trí con trỏ (ESC [ 6 n -> ESC [ y ; x R). Thành công: trả 1, y ở ô 25, x ở ô 26. Lỗi: trả 0, hai ô bằng 0
define rt_cur_query() {
    rt_store(rt_cell(25), 0)
    rt_store(rt_cell(26), 0)
    if (rt_isatty() != 1) { return 0 }
    old = rt_alloc(128)
    cur = rt_alloc(128)
    got = rt_alloc(64)
    if (rt_sys(rt_sysno(3), 0, rt_const(0), old) != 0) { return 0 }
    rt_memcpy(cur, old, 128)
    rt_store32(cur + rt_const(3), rt_and(rt_load32(cur + rt_const(3)), rt_xor(rt_const(2), 4294967295)))
    rt_store32(cur, rt_and(rt_load32(cur), rt_xor(rt_const(6), 4294967295)))
    rt_store8(cur + rt_const(4), 0)
    rt_store8(cur + rt_const(5), 2)
    rt_sys(rt_sysno(3), 0, rt_const(1), cur)
    rt_write(1, "\x1b[6n", 4)
    n = 0
    going = 1
    while (going == 1 and n < 60) {
        r = rt_sys(rt_sysno(0), 0, got + n, 1)
        if (r <= 0) { going = 0 }
        else {
            if (rt_load8(got + n) == 82) { going = 0 }
            n = n + 1
        }
    }
    rt_sys(rt_sysno(3), 0, rt_const(1), old)
    if (n < 6) { return 0 }
    if (rt_load8(got + n - 1) != 82) { return 0 }
    i = 0
    while (i < n and rt_load8(got + i) != 91) { i = i + 1 }
    i = i + 1
    y = 0
    while (i < n and rt_load8(got + i) >= 48 and rt_load8(got + i) <= 57) {
        y = y * 10 + rt_load8(got + i) - 48
        i = i + 1
    }
    if (i >= n or rt_load8(got + i) != 59) { return 0 }
    i = i + 1
    x = 0
    while (i < n and rt_load8(got + i) >= 48 and rt_load8(got + i) <= 57) {
        x = x * 10 + rt_load8(got + i) - 48
        i = i + 1
    }
    rt_store(rt_cell(25), y)
    rt_store(rt_cell(26), x)
    return 1
}

// w (số nguyên gắn thẻ): 1 = trả drive [y, x], 3 = trả y, 5 = trả x
define rt_cur_pos(w) {
    rt_cur_query()
    y = rt_load(rt_cell(25))
    x = rt_load(rt_cell(26))
    if (w == 3) { return rt_mkint(y) }
    if (w == 5) { return rt_mkint(x) }
    d = rt_drive_new()
    rt_drive_push(d, rt_mkint(y))
    rt_drive_push(d, rt_mkint(x))
    return d
}

// kích thước console: y = số dòng, x = số cột (0 nếu không phải terminal)
define rt_con_size(w) {
    buf = rt_alloc(16)
    rt_store(buf, 0)
    r = rt_sys(rt_sysno(3), 1, rt_const(7), buf)
    if (r != 0) {
        rt_store(buf, 0)
        r = rt_sys(rt_sysno(3), 0, rt_const(7), buf)
    }
    y = 0
    x = 0
    if (r == 0) {
        y = rt_load8(buf) + rt_load8(buf + 1) * 256
        x = rt_load8(buf + 2) + rt_load8(buf + 3) * 256
    }
    if (w == 3) { return rt_mkint(y) }
    if (w == 5) { return rt_mkint(x) }
    d = rt_drive_new()
    rt_drive_push(d, rt_mkint(y))
    rt_drive_push(d, rt_mkint(x))
    return d
}

// đặt con trỏ tới dòng y, cột x (tính từ 1)
define rt_cur_move(y, x) {
    if (rt_type(y) != 1 or rt_type(x) != 1) { rt_die("lỗi: system.cursor.move(y, x) cần hai số nguyên") }
    if (rt_isatty() == 1) {
        rt_write(1, "\x1b[", 2)
        s = rt_itoa((y - 1) / 2)
        rt_write(1, rt_sdata(s), rt_slen(s))
        rt_write(1, ";", 1)
        s = rt_itoa((x - 1) / 2)
        rt_write(1, rt_sdata(s), rt_slen(s))
        rt_write(1, "H", 1)
    }
    return 0
}

// f: 3 = hiện con trỏ, 1 = ẩn
define rt_cur_show(f) {
    if (rt_isatty() == 1) {
        if (f == 3) { rt_write(1, "\x1b[?25h", 6) }
        else { rt_write(1, "\x1b[?25l", 6) }
    }
    return 0
}
// ===== input: dòng chỉ gồm chữ số (có thể có dấu '-') trả về số int; còn lại trả về chuỗi =====
define rt_input_val() {
    s = rt_input_line()
    if (s == 0) { return 0 }
    n = rt_slen(s)
    d = rt_sdata(s)
    i = 0
    neg = 0
    if (n > 0) {
        if (rt_load8(d) == 45) {
            neg = 1
            i = 1
        }
    }
    lim = 9
    if (rt_wordsize() == 8) { lim = 18 }
    ok = 1
    if (n - i < 1) { ok = 0 }
    if (n - i > lim) { ok = 0 }
    v = 0
    j = i
    while (ok == 1 and j < n) {
        c = rt_load8(d + j)
        if (c < 48) { ok = 0 }
        else {
            if (c > 57) { ok = 0 }
            else { v = v * 10 + c - 48 }
        }
        j = j + 1
    }
    if (ok == 0) { return s }
    if (neg == 1) { v = 0 - v }
    return rt_mkint(v)
}

// ===== bộ nhớ thủ công: alloc / free / peek / poke =====
// Khối: [kích thước][nhãn] + dữ liệu. Ô 40 = địa chỉ khối đầu tiên, ô 41 = đầu danh sách khối trống.
// Con trỏ trả về là số int (địa chỉ). Bộ nhớ tự động của string / drive không bị ảnh hưởng.
define rt_malloc(n) {
    w = rt_wordsize()
    n = (n + 15) / 16 * 16
    if (n == 0) { n = 16 }
    prev = 0
    p = rt_load(rt_cell(41))
    while (p != 0) {
        if (rt_load(p - 2 * w) >= n) {
            nxt = rt_load(p)
            if (prev == 0) { rt_store(rt_cell(41), nxt) }
            else { rt_store(prev, nxt) }
            sz = rt_load(p - 2 * w)
            rt_store(p - w, 123456789)
            i = 0
            while (i < sz) {
                rt_store(p + i, 0)
                i = i + w
            }
            return p
        }
        prev = p
        p = rt_load(p)
    }
    b = rt_alloc(n + 2 * w)
    rt_store(b, n)
    rt_store(b + w, 123456789)
    if (rt_load(rt_cell(40)) == 0) { rt_store(rt_cell(40), b) }
    return b + 2 * w
}

define rt_blk(p) {
    w = rt_wordsize()
    s = rt_load(rt_cell(40))
    if (s == 0) { return 0 }
    if (p < s + 2 * w) { return 0 }
    if (p >= rt_load(rt_cell(0))) { return 0 }
    if (rt_and(p, 7) != 0) { return 0 }
    if (rt_load(p - w) != 123456789) { return 0 }
    return 1
}

define rt_u_alloc(n) {
    if (rt_type(n) != 1) { rt_die("lỗi: alloc(n) cần n là số nguyên") }
    k = (n - 1) / 2
    if (k < 0) { rt_die("lỗi: alloc(n) cần n >= 0") }
    return rt_malloc(k) * 2 + 1
}

define rt_u_free(p) {
    if (rt_type(p) != 1) { rt_die("lỗi: free(p) cần con trỏ do alloc trả về") }
    a = (p - 1) / 2
    if (rt_blk(a) == 0) { rt_die("lỗi: free: con trỏ không hợp lệ hoặc đã được free") }
    rt_store(a - rt_wordsize(), 987654321)
    rt_store(a, rt_load(rt_cell(41)))
    rt_store(rt_cell(41), a)
    return 0
}

define rt_u_peek(p, i) {
    if (rt_type(p) != 1) { rt_die("lỗi: peek(p, i) cần con trỏ do alloc trả về") }
    if (rt_type(i) != 1) { rt_die("lỗi: peek(p, i) cần i là số nguyên") }
    a = (p - 1) / 2
    if (rt_blk(a) == 0) { rt_die("lỗi: peek: con trỏ không hợp lệ hoặc đã được free") }
    k = (i - 1) / 2
    if (k < 0) { rt_die("lỗi: peek: chỉ số nằm ngoài khối nhớ") }
    if (k >= rt_load(a - 2 * rt_wordsize())) { rt_die("lỗi: peek: chỉ số nằm ngoài khối nhớ") }
    return rt_load8(a + k) * 2 + 1
}

define rt_u_poke(p, i, v) {
    if (rt_type(p) != 1) { rt_die("lỗi: poke(p, i, v) cần con trỏ do alloc trả về") }
    if (rt_type(i) != 1) { rt_die("lỗi: poke(p, i, v) cần i là số nguyên") }
    if (rt_type(v) != 1) { rt_die("lỗi: poke(p, i, v) cần v là số nguyên (một byte)") }
    a = (p - 1) / 2
    if (rt_blk(a) == 0) { rt_die("lỗi: poke: con trỏ không hợp lệ hoặc đã được free") }
    k = (i - 1) / 2
    if (k < 0) { rt_die("lỗi: poke: chỉ số nằm ngoài khối nhớ") }
    if (k >= rt_load(a - 2 * rt_wordsize())) { rt_die("lỗi: poke: chỉ số nằm ngoài khối nhớ") }
    rt_store8(a + k, rt_and((v - 1) / 2, 255))
    return v
}

// ===== file: system.file.* =====
define rt_fpath(path) {
    if (rt_type(path) != 3) { rt_die("lỗi: system.file: đường dẫn phải là chuỗi") }
    return rt_sdata(path)
}

define rt_f_read(path) {
    pp = rt_fpath(path)
    fd = rt_sys(rt_sysno(4), pp, 0, 0)
    if (fd < 0) { return 0 }
    sz = rt_sys(rt_sysno(7), fd, 0, 2)
    if (sz < 0) {
        rt_sys(rt_sysno(5), fd, 0, 0)
        return 0
    }
    if (sz > 100000000) {
        rt_sys(rt_sysno(5), fd, 0, 0)
        return 0
    }
    rt_sys(rt_sysno(7), fd, 0, 0)
    s = rt_strnew(sz)
    d = rt_sdata(s)
    n = 0
    while (n < sz) {
        r = rt_sys(rt_sysno(0), fd, d + n, sz - n)
        if (r <= 0) {
            rt_store(s + rt_wordsize(), n)
            rt_store8(d + n, 0)
            sz = n
        } else { n = n + r }
    }
    rt_sys(rt_sysno(5), fd, 0, 0)
    return s
}

define rt_f_put(path, v, app) {
    pp = rt_fpath(path)
    s = rt_tostr(v)
    fl = rt_const(8)
    if (app == 1) { fl = rt_const(9) }
    fd = rt_sys(rt_sysno(4), pp, fl, 420)
    if (fd < 0) { return 2 }
    r = rt_write(fd, rt_sdata(s), rt_slen(s))
    rt_sys(rt_sysno(5), fd, 0, 0)
    if (r != 0) { return 2 }
    return 4
}
define rt_f_write(path, v) { return rt_f_put(path, v, 0) }
define rt_f_append(path, v) { return rt_f_put(path, v, 1) }

define rt_f_exists(path) {
    return rt_bool(rt_sys(rt_sysno(8), rt_fpath(path), 0, 0) == 0)
}

define rt_f_delete(path) {
    return rt_bool(rt_sys(rt_sysno(6), rt_fpath(path), 0, 0) == 0)
}

define rt_f_size(path) {
    fd = rt_sys(rt_sysno(4), rt_fpath(path), 0, 0)
    if (fd < 0) { return 0 }
    sz = rt_sys(rt_sysno(7), fd, 0, 2)
    rt_sys(rt_sysno(5), fd, 0, 0)
    if (sz < 0) { return 0 }
    return rt_mkint(sz)
}
// ===== i386 trần (Multiboot): "syscall" là hàm này; chữ ra VGA 80x25 + cổng serial COM1, phím từ PS/2 + COM1 =====
// Ô: 50 hàng, 51 cột, 52 đã khởi tạo, 53 shift, 54 caps, 55 tiền tố 0xE0, 56 bộ đệm dòng, 57 độ dài dòng, 58 vị trí đọc
define rt_bare_ser_ok() {
    return rt_inb(1021) != 255
}

define rt_bare_ser_put(c) {
    if (rt_bare_ser_ok() == 0) { return 0 }
    i = 0
    while (i < 100000 and rt_and(rt_inb(1021), 32) == 0) { i = i + 1 }
    rt_outb(1016, c)
    return 0
}

define rt_bare_vga_cursor() {
    pos = rt_load(rt_cell(50)) * 80 + rt_load(rt_cell(51))
    rt_outb(980, 14)
    rt_outb(981, pos / 256)
    rt_outb(980, 15)
    rt_outb(981, rt_and(pos, 255))
    return 0
}

define rt_bare_vga_scroll() {
    i = 0
    while (i < 960) {
        rt_store32(753664 + i * 4, rt_load32(753824 + i * 4))
        i = i + 1
    }
    i = 0
    while (i < 40) {
        rt_store32(757504 + i * 4, 119539488)
        i = i + 1
    }
    return 0
}

define rt_bare_vga_put(c) {
    row = rt_load(rt_cell(50))
    col = rt_load(rt_cell(51))
    if (c == 10) {
        col = 0
        row = row + 1
    } else {
        if (c == 13) { col = 0 }
        else {
            if (c == 8) {
                if (col > 0) { col = col - 1 }
            } else {
                if (c == 9) { col = rt_and(col + 8, 248) }
                else {
                    if (c >= 32 and c < 127) {
                        a = 753664 + (row * 80 + col) * 2
                        rt_store8(a, c)
                        rt_store8(a + 1, 7)
                        col = col + 1
                    }
                }
            }
        }
    }
    if (col >= 80) {
        col = 0
        row = row + 1
    }
    if (row >= 25) {
        rt_bare_vga_scroll()
        row = 24
    }
    rt_store(rt_cell(50), row)
    rt_store(rt_cell(51), col)
    rt_bare_vga_cursor()
    return 0
}

define rt_bare_init() {
    if (rt_load(rt_cell(52)) == 1) { return 0 }
    rt_store(rt_cell(52), 1)
    if (rt_bare_ser_ok() == 1) {
        rt_outb(1017, 0)
        rt_outb(1019, 128)
        rt_outb(1016, 1)
        rt_outb(1017, 0)
        rt_outb(1019, 3)
        rt_outb(1018, 199)
        rt_outb(1020, 11)
    }
    i = 0
    while (i < 1000) {
        rt_store32(753664 + i * 4, 119539488)
        i = i + 1
    }
    return 0
}

define rt_bare_putc(c) {
    rt_bare_init()
    if (c == 10) { rt_bare_ser_put(13) }
    rt_bare_ser_put(c)
    rt_bare_vga_put(c)
    return 0
}

define rt_bare_write(p, n) {
    i = 0
    while (i < n) {
        rt_bare_putc(rt_load8(p + i))
        i = i + 1
    }
    return n
}

// một ký tự từ bàn phím PS/2 (bảng quét US, set 1) hoặc COM1; chờ (bận) tới khi có
define rt_bare_getc() {
    rt_bare_init()
    while (true) {
        if (rt_bare_ser_ok() == 1) {
            if (rt_and(rt_inb(1021), 1) == 1) {
                c = rt_inb(1016)
                if (c == 13) { return 10 }
                if (c == 127) { return 8 }
                return c
            }
        }
        if (rt_and(rt_inb(100), 1) == 1) {
            sc = rt_inb(96)
            if (sc == 224) { rt_store(rt_cell(55), 1) }
            else {
                ext = rt_load(rt_cell(55))
                rt_store(rt_cell(55), 0)
                if (ext == 0) {
                    if (sc == 42 or sc == 54) { rt_store(rt_cell(53), 1) }
                    else {
                        if (sc == 170 or sc == 182) { rt_store(rt_cell(53), 0) }
                        else {
                            if (sc == 58) { rt_store(rt_cell(54), 1 - rt_load(rt_cell(54))) }
                            else {
                                if (sc < 58) {
                                    sh = rt_load(rt_cell(53))
                                    base = rt_load8("\x01\x1b\x31\x32\x33\x34\x35\x36\x37\x38\x39\x30\x2d\x3d\x08\x09\x71\x77\x65\x72\x74\x79\x75\x69\x6f\x70\x5b\x5d\x0a\x01\x61\x73\x64\x66\x67\x68\x6a\x6b\x6c\x3b\x27\x60\x01\x5c\x7a\x78\x63\x76\x62\x6e\x6d\x2c\x2e\x2f\x01\x2a\x01\x20" + sc)
                                    ch = base
                                    if (base >= 97 and base <= 122) {
                                        up = sh
                                        if (rt_load(rt_cell(54)) == 1) { up = 1 - up }
                                        if (up == 1) { ch = base - 32 }
                                    } else {
                                        if (sh == 1) { ch = rt_load8("\x01\x1b\x21\x40\x23\x24\x25\x5e\x26\x2a\x28\x29\x5f\x2b\x08\x09\x51\x57\x45\x52\x54\x59\x55\x49\x4f\x50\x7b\x7d\x0a\x01\x41\x53\x44\x46\x47\x48\x4a\x4b\x4c\x22\x3a\x7e\x01\x7c\x5a\x58\x43\x56\x42\x4e\x4d\x3c\x3e\x3f\x01\x2a\x01\x20" + sc) }
                                    }
                                    if (ch != 1) { return ch }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return 0
}

// đọc một dòng (có echo và sửa bằng backspace) vào bộ đệm dòng
define rt_bare_getline() {
    buf = rt_load(rt_cell(56))
    if (buf == 0) {
        buf = rt_alloc(512)
        rt_store(rt_cell(56), buf)
    }
    n = 0
    going = 1
    while (going == 1) {
        c = rt_bare_getc()
        if (c == 10) {
            rt_bare_putc(10)
            rt_store8(buf + n, 10)
            n = n + 1
            going = 0
        } else {
            if (c == 8) {
                if (n > 0) {
                    n = n - 1
                    rt_bare_putc(8)
                    rt_bare_putc(32)
                    rt_bare_putc(8)
                }
            } else {
                if (c >= 32 and c != 127 and n < 500) {
                    rt_store8(buf + n, c)
                    n = n + 1
                    rt_bare_putc(c)
                }
            }
        }
    }
    rt_store(rt_cell(57), n)
    rt_store(rt_cell(58), 0)
    return 0
}

define rt_bare_read(p, n) {
    if (rt_load(rt_cell(58)) >= rt_load(rt_cell(57))) { rt_bare_getline() }
    pos = rt_load(rt_cell(58))
    k = rt_load(rt_cell(57)) - pos
    if (k > n) { k = n }
    rt_memcpy(p, rt_load(rt_cell(56)) + pos, k)
    rt_store(rt_cell(58), pos + k)
    return k
}

define rt_bare_exit(code) {
    txt = "\n[2oLang] chuong trinh da ket thuc, CPU dung.\n"
    rt_bare_write(txt, rt_cstrlen(txt))
    rt_outb(244, code)
    rt_halt()
    return 0
}

define rt_bare_sys(no, a, b, c) {
    if (no == 4) {
        if (a == 1 or a == 2) { return rt_bare_write(b, c) }
        return 0 - 9
    }
    if (no == 3) {
        if (a == 0) { return rt_bare_read(b, c) }
        return 0 - 9
    }
    if (no == 1) { rt_bare_exit(a) }
    if (no == 168) {
        rt_bare_delay(c)
        return 0
    }
    return 0 - 38
}
// ===== thời gian: delay_us/ms/s/min/h(n) và time_us/ms/s() =====
define rt_sleep_ms(ms) {
    while (ms > 0) {
        c = ms
        if (c > 1000000) { c = 1000000 }
        rt_sys(rt_sysno(9), 0, 0, c)
        ms = ms - c
    }
    return 0
}

// ngủ v * mul / dv mili giây (v là số int hoặc float, làm tròn lên tới 1 ms)
define rt_delay(v, mul, dv) {
    t = rt_type(v)
    if (t != 1 and t != 2) { rt_die("lỗi: delay_*() cần một số") }
    if (t == 1) {
        n = (v - 1) / 2
        if (n <= 0) { return 0 }
        if (n > 1000000000) { rt_die("lỗi: delay_*(): thời gian chờ quá lớn") }
        if (n > 1000000000 / mul) { rt_die("lỗi: delay_*(): thời gian chờ quá lớn") }
        ms = n * mul / dv
        if (ms * dv < n * mul) { ms = ms + 1 }
        rt_sleep_ms(ms)
        return 0
    }
    rt_tonum(v, rt_cell(19))
    rt_i2f(rt_cell(20), mul)
    rt_fop(2, rt_cell(19), rt_cell(19), rt_cell(20))
    rt_i2f(rt_cell(20), dv)
    rt_fop(3, rt_cell(19), rt_cell(19), rt_cell(20))
    rt_i2f(rt_cell(20), 0)
    r = rt_fcmp(rt_cell(19), rt_cell(20))
    if (r == 1) { return 0 }
    if (r == 0) { return 0 }
    rt_i2f(rt_cell(20), 1000000000)
    r = rt_fcmp(rt_cell(19), rt_cell(20))
    if (r == 2) { rt_die("lỗi: delay_*(): thời gian chờ quá lớn") }
    if (r == 3) { rt_die("lỗi: delay_*(): giá trị không hợp lệ") }
    rt_i2f(rt_cell(20), 999)
    rt_i2f(rt_cell(21), 1000)
    rt_fop(3, rt_cell(20), rt_cell(20), rt_cell(21))
    rt_fop(0, rt_cell(19), rt_cell(19), rt_cell(20))
    rt_sleep_ms(rt_f2i(rt_cell(19)))
    return 0
}
define rt_u_delay_us(v) { return rt_delay(v, 1, 1000) }
define rt_u_delay_ms(v) { return rt_delay(v, 1, 1) }
define rt_u_delay_s(v) { return rt_delay(v, 1000, 1) }
define rt_u_delay_min(v) { return rt_delay(v, 60000, 1) }
define rt_u_delay_h(v) { return rt_delay(v, 3600000, 1) }

// thời gian hiện tại tính từ 1970-01-01: which 0 = micro giây, 1 = mili giây, 2 = giây; nil nếu không có đồng hồ
define rt_gettime(which) {
    tv = rt_cell(30)
    w = rt_wordsize()
    rt_store(tv, 0)
    rt_store(tv + 8, 0)
    r = rt_sys(rt_sysno(10), tv, 0, 0)
    if (r < 0) { return 0 }
    sec = rt_load(tv)
    us = rt_load(tv + w)
    if (rt_os() == 1) { us = rt_load32(tv + 8) }
    if (w == 8) {
        if (which == 0) { return rt_mkint(sec * 1000000 + us) }
        if (which == 1) { return rt_mkint(sec * 1000 + us / 1000) }
        return rt_mkint(sec)
    }
    if (which == 2) { return rt_mkint(sec) }
    rt_i2f(rt_cell(19), sec)
    k = 1000
    if (which == 0) { k = 1000000 }
    rt_i2f(rt_cell(20), k)
    rt_fop(2, rt_cell(19), rt_cell(19), rt_cell(20))
    u = us
    if (which == 1) { u = us / 1000 }
    rt_i2f(rt_cell(20), u)
    rt_fop(0, rt_cell(19), rt_cell(19), rt_cell(20))
    return rt_mkf(rt_cell(19))
}
define rt_u_time_us() { return rt_gettime(0) }
define rt_u_time_ms() { return rt_gettime(1) }
define rt_u_time_s() { return rt_gettime(2) }

// i386 trần: chờ bằng bộ đếm PIT kênh 0 (1,193182 MHz)
define rt_bare_delay(ms) {
    target = ms * 1193
    el = 0
    rt_outb(67, 0)
    prev = rt_inb(64) + rt_inb(64) * 256
    while (el < target) {
        rt_outb(67, 0)
        cur = rt_inb(64) + rt_inb(64) * 256
        d = prev - cur
        if (d < 0) { d = d + 65536 }
        el = el + d
        prev = cur
    }
    return 0
}
)2o"
