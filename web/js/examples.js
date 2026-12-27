// Chương trình mẫu cho trình soạn thảo (mỗi mẫu là một dự án nhiều file)
export const EXAMPLES = [
  { id: 'hello', title: 'Xin chào', files: { 'main.2o': `// Chương trình đầu tiên: chỉ cần khối entry
entry {
    msg "Xin chào 2oLang!\\n", green;
    ten = "thế giới";
    msg "Chào " + ten + "\\n";
}
` } },
  { id: 'tonghop', title: 'Tổng hợp cú pháp', files: { 'main.2o': `// Biến, toán tử, chuỗi, rẽ nhánh, vòng lặp, hàm, obj, drive
global {
    int diem = 0;
}

var {
    db int hp = 60;
    db float pi = 3.14159;
    db string ten = "Peter";
    db string ho = "Griffin";
    db drive foods = "apple", "fish", "potato";
}

obj Mike {
    public {
        tuoi = 25;
    }
    private {
        tai_san = 15000;
    }
}

define binh_phuong(x) {
    return x * x;
}

entry {
    msg "my name is: " + ten ho + "\\n";
    msg "pi * 2 = " + (pi * 2) + "\\n", cyan;

    if (hp > 75) { msg "ổn\\n", green; }
    else if (hp > 1 and hp < 75) { msg "cẩn thận\\n", yellow; }
    else { msg "thua\\n", red; }

    i = 0;
    while (i < 5) {
        i = i + 1;
        diem = diem + binh_phuong(i);
        msg i"\\n";
    }
    msg "diem = " + diem + "\\n";

    drive(foods).add("chanh", 2);
    drive(foods).rm("fish");
    msg foods;
    msg "\\n";
    msg "so phần tử: " + element foods + "\\n";

    Mike.tai_san = 15000^2;
    msg Mike.tuoi"\\n";
    msg Mike.tai_san"\\n";
    msg "xúc xắc: " + random(1 to 6) + "\\n";
    exit;
}
` } },
  { id: 'class', title: 'Class và đối tượng', files: { 'main.2o': `// class, new, phương thức, public/private
class Nguoi {
    public {
        string ten = "Jack";
        int tuoi = 20;
        bool family = true;
    }

    public define int SinhNhat() {
        tuoi = tuoi + 1;
        return tuoi;
    }

    public define void DatTen(string t) {
        ten = t;
    }

    private {
        string bi_mat = "chỉ entry và phương thức đọc được";
    }
}

entry {
    obj a = Nguoi new();
    obj b = Nguoi new();

    msg a.SinhNhat();   // chỉ đối tượng a
    msg "\\n";
    msg a.tuoi + " " + b.tuoi + "\\n";
    SinhNhat();         // gọi trên TẤT CẢ đối tượng
    msg a.tuoi + " " + b.tuoi + "\\n";
    b.DatTen("Mike");
    msg a.ten + " " + b.ten + "\\n";
    msg a.bi_mat + "\\n", gray;
}
` } },
  { id: 'input', title: 'Nhập dữ liệu (input)', files: { 'main.2o': `// Đọc dòng, so sánh input với số, chuỗi if/else if toàn input
entry {
    msg "Tên bạn là gì? ";
    input ten;
    msg "Xin chào, " + ten + "!\\n", cyan;

    msg "Nhập một số: ";
    if (input > 100) { msg "lớn hơn 100\\n"; }   // input được so sánh theo số
    else { msg "không lớn hơn 100\\n"; }

    msg "Gõ lệnh (hep / m): ";
    if (input "hep") { msg "nhận hep\\n"; }
    else if (input "m") { msg "nhận m\\n"; }
    else { msg "không rõ lệnh\\n", red; }
}
` } },
  { id: 'snt', title: 'Số nguyên tố', files: { 'main.2o': `define la_nguyen_to(n) {
    if (n < 2) { return false; }
    i = 2;
    while (i * i <= n) {
        if (n % i == 0) { return false; }
        i = i + 1;
    }
    return true;
}

entry {
    dem = 0;
    n = 2;
    while (dem < 20) {
        if (la_nguyen_to(n)) {
            msg n + " ";
            dem = dem + 1;
        }
        n = n + 1;
    }
    msg "\\n";
}
` } },
  { id: 'fib', title: 'Đo hiệu năng (fib 35)', files: { 'main.2o': `// Biên dịch sang Wasm nên chạy rất nhanh
define fib(n) {
    if (n < 2) { return n; }
    return fib(n - 1) + fib(n - 2);
}

entry {
    msg "fib(35) = " + fib(35) + "\\n";
    s = 0;
    i = 0;
    while (i < 100000000) {
        s = s + i % 7;
        i = i + 1;
    }
    msg "tổng 1e8 vòng = " + s + "\\n", green;
}
` } },
  { id: 'import', title: 'Nhiều file (#import)', files: {
    'main.2o': `#import "tien_ich.2o"
#import <CioStyle>

entry {
    printf("Tổng 1..10 = " + tong(10) + "\\n");
}
`,
    'tien_ich.2o': `define tong(n) {
    s = 0;
    i = 1;
    while (i <= n) {
        s = s + i;
        i = i + 1;
    }
    return s;
}
` } },
];
