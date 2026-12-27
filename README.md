# 2oLang

Trình biên dịch cho ngôn ngữ lập trình **2oLang**: đọc file `.2o` và **sinh thẳng mã máy** (không qua C, assembler hay linker ngoài, không cần libc). Trình biên dịch viết bằng C++17.

```Bash
./2oLang <file đầu vào> '-(<mục tiêu>)->' <file đầu ra>
```

> Trong shell hãy đặt `'-(...)->'` trong dấu nháy, vì `( )` và `>` có nghĩa đặc biệt với shell.
> Cách viết tương đương: `./2oLang main.2o -t Alpine64bits -o main`

| Mục tiêu | Kết quả |
|---|---|
| `Alpine32bits` | ELF32 i386, chạy trên Alpine, Ubuntu và mọi Linux |
| `Alpine64bits` | ELF64 x86_64, chạy trên Alpine, Ubuntu và mọi Linux |
| `MacOS` | Mach-O x86_64 (xem mục *Giới hạn*) |
| `i386` | **hệ điều hành** i386: flat binary có tiêu đề Multiboot, nạp tại `0x00100000`, tự chạy trên máy trần (xem bên dưới) |
| `x86_64` | mã máy thô x86_64 (flat binary, syscall Linux), nạp tại `0x400000` |

Mã máy thô `x86_64` nằm liên tục: code, rồi data, rồi 256 MB heap (vùng nhớ này phải ghi được và đã được xoá về 0). Đổi địa chỉ nạp bằng `--org <địa chỉ>`.

### i386: chạy như một hệ điều hành

`-t i386` sinh một file `.bin` **không cần hệ điều hành bên dưới**: đầu file là tiêu đề Multiboot, nên bất kỳ bộ nạp Multiboot nào cũng nạp được:

```sh
./2oLang chuongtrinh.2o -t i386 -o os.bin
qemu-system-i386 -kernel os.bin                    # cửa sổ VGA + bàn phím
qemu-system-i386 -kernel os.bin -nographic         # dùng cổng serial ngay trên terminal
# hoặc GRUB:  menuentry "2oLang" { multiboot /os.bin }
```

Chương trình tự bật SSE/FPU, đặt stack, rồi chạy. Chữ ra **VGA 80x25 và cổng serial COM1** cùng lúc; `input` đọc **bàn phím PS/2 (bố cục US) và COM1**, có echo và sửa bằng Backspace theo từng dòng. Heap 16 MB.
`exit n` in một dòng thông báo rồi dừng CPU (ghi `n` vào cổng `0xF4` nên QEMU với `-device isa-debug-exit` thoát được).

Khác với bản Linux: không có file (`system.file.*` trả `nil`/`false`), `msg ..., màu` và `system.console/cursor` không có tác dụng, VGA chỉ hiện ASCII (tiếng Việt có dấu chỉ đi ra serial). Máy này không có QEMU nên `make test` kiểm thử bản `i386` bằng một trình giả lập x86 nhỏ viết sẵn (`tests/baremetal/emu386.py`); chưa thử trên máy thật hay QEMU.

## Build

```sh
make            # ra ./2oLang
make static     # build tĩnh (dùng cho Alpine/musl)
make test       # chạy bộ test
```

Cần `g++` hỗ trợ C++17 và `make`. CI (`.github/workflows/build.yml`) build và test trên Ubuntu, Alpine 64 bit và Alpine 32 bit (có thêm một job macOS không chặn pipeline).

## Ngôn ngữ

**File được biên dịch** (file chính) **chỉ bắt buộc** có khối `entry { }`; `global { }` và `var { }` muốn dùng thì thêm, thứ tự tuỳ ý. File được `#import` thì không bắt buộc khối nào, thường chỉ cần `var { }` kèm các `define`.

```
global {          // biến toàn cục: KHÔNG dùng db
    int gcount = 0;
}

var {             // biến nội bộ: BẮT BUỘC dùng db
    db int a = 6;                       // số nguyên
    db float b = 7.3667;                // số thực
    db string name = "Jack";            // chuỗi
    db drive number = "1", "2", name, a; // ổ dữ liệu (mảng)
}

entry {           // điểm bắt đầu; trong hàm/entry bỏ cả db và kiểu dữ liệu
    x = a * 2;
    msg "x = " + x + "\n", green;
}
```

- `nil` là không có giá trị. `true`/`false` là giá trị logic (kiểu `bool`).
- Dấu `;` có thể bỏ khi câu lệnh kết thúc bằng xuống dòng.
- Gán vào tên chưa khai báo trong hàm/entry sẽ tạo biến cục bộ; nếu tên đã có (xem thứ tự tìm biến ở mục *Liên kết*) thì gán vào biến đó. Vì vậy `a = a + 1;` trong entry cộng thêm 1 vào biến `a` đã khai báo.
- Chú thích: `// ...` và `/* ... */`.

### Kiểu dữ liệu

| Kiểu | Giá trị |
|---|---|
| `int` | `-2147483648` .. `2147483647` |
| `short` | `-32768` .. `32767` |
| `char` | `-128` .. `127` |
| `long` | số nguyên cỡ lớn (xem *Giới hạn*: 63 bit trên x86_64, 31 bit trên i386) |
| `bool` | `true` / `false` |
| `float`, `double` | số thực, in ra tối đa 15 chữ số thập phân |
| `long double` | hiện tính như `double` (chưa có độ chính xác cao hơn) |
| `string`, `drive` | như trước |

Biến khai báo kiểu số (trong `global`, `var`, hoặc trường của `class`) được kiểm tra mỗi lần gán: giá trị viết thẳng sai kiểu hoặc ngoài khoảng thì báo lỗi lúc biên dịch, giá trị tính ra lúc chạy ngoài khoảng thì chương trình dừng với `lỗi: ... vượt phạm vi của kiểu short`. Số thực gán vào biến nguyên bị cắt phần lẻ, số nguyên gán vào biến `float`/`double` thành số thực, giá trị bất kỳ gán vào `bool` thành `true`/`false` theo quy tắc điều kiện. `nil` gán được vào mọi kiểu. Phép so sánh (`== != < > <= >=`) luôn ra `bool`.

### Toán tử

| | |
|---|---|
| `+ - * /` `%` | Chia hết thì ra số nguyên, không thì ra số thực (lấy 15 chữ số sau dấu `.`, có làm tròn). Chia cho 0 báo lỗi lúc chạy. |
| `a^b` | Luỹ thừa (kết hợp phải). Số nguyên tràn tự chuyển sang số thực. |
| `== != < > <= >=` | So sánh. |
| `and` `or` `not` (`!`) | Logic, tính tắt (short-circuit). |
| `random(a to b)` | Số nguyên ngẫu nhiên trong đoạn `[a, b]` (gồm cả hai đầu). `random()` ra số thực trong `[0, 1)`. |

### Chuỗi

```
msg len ten;                  // độ dài (tính theo ký tự UTF-8)
msg "tên: " + ten ho + "\n";  // nối bằng + hoặc đặt cạnh nhau: ten ho, i"\n"
msg element foods;            // số phần tử của drive
```

`msg` in giá trị, có thể thêm màu: `msg "x", red;` (`black red green yellow blue magenta cyan white gray`). Màu chỉ được in ra khi đầu ra là terminal.

Escape trong chuỗi: `\n \t \r \0 \e \\ \" \xHH`.

### Điều kiện và vòng lặp

```
if (hp > 75) {msg "ổn\n", green;}
else if (hp > 1 and hp < 75) {msg "cẩn thận\n", yellow;}
else {msg "thua\n";}

while (i < 10) { i = i + 1; }   // sai điều kiện thì thoát
while () { ... break; ... continue; }   // không điều kiện, thoát bằng break
while (true) { ... }            // vô điều kiện, KHÔNG dùng break (báo lỗi); dùng exit/return
```

#### switch / case

```
switch (a) {
    case 1 { msg "một"; }
    case 2, 3 { msg "hai hoặc ba"; }   // nhiều giá trị cho một nhánh
    default { msg "khác"; }            // tuỳ chọn
}
```

- So sánh bằng `==` (dùng được với số, chuỗi...). Chỉ chạy đúng một nhánh, **không** chạy tiếp sang nhánh sau.
- `break;` trong `switch` thoát khỏi `switch`; `continue;` thuộc vòng lặp `while` bao ngoài.
- Biến cục bộ có thể khai báo kiểu C: `var int a = 10;` (trong `entry`/hàm; kiểu chỉ để đọc cho rõ, không kiểm tra).

### Hàm, class, đối tượng, drive

Hàm có thể ghi kiểu hàm và kiểu tham số, hoặc viết gọn không kiểu như cũ:

```
define <kiểu hàm> <tên hàm>(<kiểu> <tham số>, ...) { ... }

define void print(string str) { msg str; }
define int nhan(int a, int b) { return a * b; }
define binh_phuong(x) { return x * x; }     // không ghi kiểu vẫn dùng được
```

Kiểu hàm và kiểu tham số hiện chỉ để ghi chú và được kiểm tra là kiểu hợp lệ (kiểu có sẵn hoặc tên `class`); riêng hàm `void` không được `return` giá trị. Kiểu có sẵn dùng được: `int short char long bool float double long double string drive void obj`.

**class** gồm trường có kiểu và phương thức; `public`/`private` áp cho cả hai. Tạo đối tượng bằng `obj ten = TenClass new();`.

```
class Nguoi {
    public {
        string ten = "Jack";
        int tuoi = 20;
    }
    public define int SinhNhat() {     // trong phương thức dùng thẳng tên trường
        tuoi = tuoi + 1;
        return tuoi;
    }
    private { string real_job = "that nghiep"; }
}

entry {
    obj a = Nguoi new();
    obj b = Nguoi new();
    msg a.ten;
    a.SinhNhat();      // chỉ đối tượng a
    SinhNhat();        // mọi đối tượng đang có phương thức SinhNhat
    // msg a.real_job;  // LỖI: private không đọc được từ entry
}
```

- Trường và phương thức `private` **chỉ dùng được bên trong phương thức của chính class đó** (kể cả đối tượng khác cùng class, ví dụ `khac.real_job`). `entry`, hàm thường và phương thức của class khác đều bị chặn: lỗi lúc biên dịch khi nhìn thấy rõ, còn lại lỗi lúc chạy. Gọi phương thức private của chính mình trong class viết `this.TenPhuongThuc()`. Trường `public` thì `entry` và phương thức của class được đọc và **sửa**.
- `Ten();` không có đối tượng đứng trước, khi không có hàm thường cùng tên, gọi phương thức đó trên **tất cả** đối tượng hiện có thuộc class có phương thức đó (kết quả là `nil`). Đối số được tính lại ở mỗi đối tượng.
- Trường có kiểu số được kiểm tra khoảng giá trị mỗi lần gán, giống biến. Phương thức không được đặt tên `add`/`rm` (dành cho drive).
#### protected, nhóm trong class và khối gom code

```
class Test {
    protected { int protect = 69; }          // protected: chỉ trong class, mọi nhóm đều dùng được

    group Test2 {                                 // nhóm (lồng nhau được): gọi bằng đường dẫn obj.Test2.Test3.ham()
        group Test3 {
            public define void ban() {
                one();                       // OK: one là protected ở gốc class
                // two();                    // LỖI nếu two là private ở nhóm ngoài (public/protected thì được)
            }
            public define void three() { msg "three\n"; }
        }
        public define void two() { one(); }
        protected define void hi() { msg protect; }   // trường protected của gốc class
    }

    protected define void one() { msg "hello\n"; }   // mọi nhóm đều gọi được
}

entry {
    obj test = Test new();
    test.Test2.Test3.three();
}
```

- **Phạm vi truy cập:**
  - `public`: gọi được ở mọi nơi (entry, class khác, mọi nhóm).
  - `protected`: chỉ trong class, kể cả mọi nhóm (lồng nhau) của class đó.
  - `private`: chỉ trong đúng chỗ khai báo. Khai báo ở gốc class thì chỉ code ở gốc class dùng được (nhóm không dùng được); khai báo trong nhóm thì chỉ code của chính nhóm đó dùng được.
  - Trong nhóm, `ten()` / `ten` tìm ở nhóm hiện tại rồi lên các nhóm ngoài; gặp thứ `private` của nhóm ngoài là lỗi. Đường dẫn (`this.G.ham()`) cũng theo đúng luật trên.
- `ten()` trong phương thức gọi phương thức của chính đối tượng này (không còn là "gọi mọi đối tượng" như ở `entry`).
- `protected` và `private` đều chặn ở ranh giới class (entry và class khác không dùng được); khác nhau ở chỗ `protected` dùng được ở mọi nhóm, `private` thì chỉ ở đúng nhóm khai báo. Kiểm tra nhóm là lúc biên dịch với tên viết thẳng; ranh giới class kiểm tra cả lúc chạy.
- **Khối gom code** `group ten { ... }` ở cấp ngoài cùng (không đặt trong class hay nhóm): chỉ để dọn code, tên tuỳ ý, trùng tên hoặc lồng nhau đều được. Bên trong viết `define`, `class`, `obj`... như bình thường và gọi thẳng (`total(1, 1)`), không cần tiền tố.

- `obj Ten { public {...} private {...} }` kiểu cũ (một đối tượng duy nhất, tạo sẵn) vẫn dùng được.

```
define binh_phuong(x) { return x * x; }

obj Mike {
    public  { tuoi = 25; chieu_cao = 181; }
    private { tai_san = 15000; }
}
// Mike.tuoi, Mike.tai_san = 99;  -> chỉ entry mới được SỬA trường; kiểu `obj` cũ này không có phương thức
// nên chỉ entry đọc được private của nó (quy tắc "chỉ class" áp dụng cho `class`).
// Hàm khác (ví dụ test()) đụng vào private hoặc sửa trường đều bị báo lỗi lúc biên dịch.

drive(a).add("chanh", 4);   // thêm vào vị trí 4 (bỏ vị trí thì thêm vào cuối)
drive(a).rm("táo");         // xoá theo giá trị
drive(a).rm(1);             // xoá phần tử số 1
a[2]                        // đọc phần tử; a[2] = "x" để gán
```

Chỉ số của drive và chuỗi **tính từ 1**, cho thống nhất với `add`/`rm`. `exit;` hoặc `exit 3;` thoát chương trình.

### Nhập

```
if (input "help") { ... }     // đọc một dòng, ra true nếu đúng là "help"
ten = input;                  // đọc một dòng, trả về chuỗi
input ten;                    // đọc một dòng vào biến ten (kết thúc khi gặp enter); chạy lại thì đọc dòng kế tiếp
input = ten;                  // cách viết khác của dòng trên
if (input alt + f4) { ... }   // chờ một phím/tổ hợp phím, ra true nếu khớp
if (input > 10) { ... }       // đọc một dòng rồi so sánh: == != < > <= >=
```

`input` đứng trước một phép so sánh thì đọc một dòng rồi so sánh. Khi so với số, dòng nhập dạng số (`15`, `-3`, `2.5`) được so theo giá trị số; không phải số thì phép so sánh cho `false` (riêng `!=` cho `true`). So với chuỗi thì so theo thứ tự chữ.

Phím hỗ trợ: chữ cái, số, `enter esc tab space backspace delete home end up down left right`, `f1`..`f12`, kết hợp với `ctrl`, `alt`, `shift` bằng dấu `+`.

`input ten;` (và `ten = input;`) dùng được trong vòng lặp để nhập nhiều dòng liên tiếp. Khi hết dữ liệu (stdin đóng, ví dụ nhập từ file hoặc Ctrl+D) thì `ten` nhận `nil`, so sánh `if (ten == nil)` để thoát vòng lặp. Lưu ý: `input ten;` với `ten` là biến luôn có nghĩa là đọc vào `ten`; muốn so sánh với một chuỗi thì viết `input "help"`.

Nếu dòng nhập **chỉ có chữ số** (có thể có dấu `-` ở đầu, tối đa 18 chữ số trên 64 bit, 9 chữ số trên 32 bit) thì `input` trả về số int, ví dụ nhập `41` thì `a = input; msg a + 1;` in `42`. Dòng có chữ khác (`12x`) vẫn là chuỗi. `input "help"` luôn so sánh dạng chuỗi.

### Lệnh hệ thống

Nhóm lệnh `system.*` làm việc với console. Lệnh không có tham số viết liền, không cần ngoặc.

```
system.console.clear         // dọn màn hình console (và xoá nhật ký console)
system.console.save          // lưu console hiện tại
system.console.load          // in toàn bộ console đã lưu
system.console.size          // [số dòng, số cột] của cửa sổ; .y là số dòng, .x là số cột
system.cursor.pos            // vị trí con trỏ nhấp nháy: [y, x] (dòng, cột, tính từ 1); .y và .x lấy từng phần
system.cursor.move(y, x)     // đặt con trỏ tới dòng y, cột x (tính từ 1)
system.cursor.hide           // ẩn con trỏ
system.cursor.show           // hiện lại con trỏ
```

```
system.console.save
msg "tạm thời\n";
system.console.clear
system.console.load          // in lại đúng những gì đã in trước khi save
msg "dòng " + system.cursor.pos.y + ", cột " + system.cursor.pos.x + "\n";
```

- **`save` / `load` làm việc trên nhật ký đầu ra:** terminal không cho chương trình đọc lại nội dung màn hình, nên 2oLang ghi lại mọi thứ `msg` đã in (kể cả màu), giữ tối đa 1 MB gần nhất. `save` chụp nhật ký đó, `load` in lại bản chụp, `clear` xoá nhật ký. Chữ do chương trình khác hay do người dùng gõ vào không nằm trong nhật ký.
- **Cần terminal thật:** `clear`, `move`, `hide`, `show` chỉ gửi mã điều khiển khi đầu ra là terminal (không in mã vào file hay ống). `cursor.pos` hỏi terminal bằng mã ANSI và chờ tối đa khoảng 0,2 giây; `size` đọc kích thước cửa sổ. Khi không phải terminal, `pos` và `size` trả `[0, 0]`.
- `system` là từ khoá, không đặt tên biến hay hàm là `system`.

### File và bộ nhớ

Đọc/ghi file (`system.file.*`):

```
system.file.write("a.txt", "xin chào\n");   // ghi đè (tạo file nếu chưa có); trả true/false
system.file.append("a.txt", 42);             // ghi nối thêm vào cuối file
s = system.file.read("a.txt");               // cả file thành một string; nil nếu không đọc được
system.file.size("a.txt")                    // số byte, nil nếu không có file
system.file.exists("a.txt")                  // true/false
system.file.delete("a.txt")                  // true/false
```

Bộ nhớ thủ công (song song với bộ nhớ tự động của string/drive, vốn không bao giờ được giải phóng):

```
p = alloc(16);       // cấp 16 byte (đã xoá về 0), p là một số int
poke(p, 0, 65);      // ghi byte (0..255) vào vị trí 0
msg peek(p, 0);      // đọc byte: 65
free(p);             // trả khối nhớ lại để alloc sau tái sử dụng
```

`peek`/`poke` kiểm tra chỉ số trong khối; `free` hai lần hoặc con trỏ sai sẽ báo lỗi rõ ràng rồi dừng chương trình.
Tên `alloc`, `free`, `peek`, `poke` là hàm dựng sẵn; nếu bạn tự `define` cùng tên thì dùng bản của bạn.

### Thời gian

```
delay_us(n); delay_ms(n); delay_s(n); delay_min(n); delay_h(n);
t = time_us(); t = time_ms(); t = time_s();   // thời gian Unix
```

- `n` là số nguyên hoặc số thực (`delay_s(1.5)`). Độ phân giải là mili giây, làm tròn lên; `n <= 0` thì không chờ.
- Mỗi lần chờ tối đa 1.000.000.000 ms (~11 ngày); lớn hơn sẽ báo lỗi.
- `time_*()` trên Linux 64-bit/macOS trả về số nguyên; trên 32-bit trả về số thực (trừ `time_s`).
- i386 (hệ điều hành trần): `delay_*` dùng bộ định thời PIT; `time_*()` trả `nil` vì không có đồng hồ thực.
- Tên `delay_*`/`time_*` có thể bị `define` của bạn ghi đè.

### Liên kết

2oLang không có thư viện chuẩn: tự viết hoặc tải về rồi nạp bằng `#import`. Đường dẫn tính từ thư mục của file đang import (rồi đến thư mục hiện tại).

```
#import "scr/shell.2o"
```

Chỉ file được biên dịch mới cần `entry`; file được import có thể chỉ có `var` và `define` (khối `entry` trong file import, nếu có, bị bỏ qua). Hàm, `obj` và `global` dùng chung cho mọi file.

**Thứ tự tìm biến** khi gặp một tên: biến cục bộ/tham số, rồi `var` của chính file đang chạy, rồi `global`, cuối cùng là `var` của các file mà nó `#import` (trực tiếp hoặc gián tiếp). Ví dụ entry gọi hàm `tang()` nằm trong file import, rồi dùng biến `dem` không có ở file chính: tìm thấy `dem` trong `var` của file import. Nếu hai file import cùng khai báo một tên thì báo lỗi "mơ hồ" (đổi tên một trong hai, hoặc khai báo tên đó ở file chính). Hàm trong file import chỉ thấy biến của chính nó và của các file nó import, không thấy biến của file chính.

## Thư viện chuẩn (`Lib/`)

Giống `<iostream>` / `<stdio.h>` của C/C++: thư mục [`Lib/`](Lib) chứa các thư viện `.2o` (lấy từ
[Twoo-Studio/2oLang_Objs](https://github.com/Twoo-Studio/2oLang_Objs)), được **nhúng thẳng vào trình biên dịch lúc build**
nên dùng được ở mọi nơi mà không cần đi kèm file nào. Gọi bằng dấu `< >` thay vì đường dẫn:

```
#import <CioStyle>

global {}
var {}
entry {
    printf("xin chao\n");
    exit;
}
```

| Thư viện | Nội dung |
|---|---|
| `CioStyle` | `printf(s)` - in chuỗi `s` ra màn hình |

- `./2oLang lib` liệt kê thư viện (nguồn: thư mục cài đặt hay nhúng sẵn).
- `./2oLang lib update` tải/cập nhật thư viện mới nhất từ [2oLang_Objs](https://github.com/Twoo-Studio/2oLang_Objs)
  vào `~/.2oLang/lib` (hoặc `$TWOO_HOME/lib`) - **không cần build lại** 2oLang. Cần `git`, hoặc `curl`/`wget` + `tar`.
- `./2oLang --list-libs` chỉ in tên các thư viện nhúng sẵn.
- Thứ tự tìm `#import <Tên>`: `-L <thư mục>` (lặp được) -> biến môi trường `TWOO_LIB` (cách nhau bằng `:`) -> `~/.2oLang/lib` (do `lib update`) -> thư viện nhúng sẵn.
  Nhờ vậy bạn có thể ghi đè hoặc thêm thư viện riêng mà không cần build lại.
- Thêm thư viện chuẩn mới: bỏ file `Tên.2o` vào `Lib/` rồi `make` (tự nhúng lại).
- `#import "đường/dẫn.2o"` vẫn dùng như cũ cho file của riêng bạn.

## Báo lỗi

Trình biên dịch báo **toàn bộ lỗi trong một lần chạy** thay vì dừng ở lỗi đầu tiên. Mỗi lỗi có `file:dòng:cột`, dòng mã và dấu `^`, cuối cùng là tổng số lỗi; khi có lỗi thì không tạo file đầu ra.

- Lỗi cú pháp (ký tự lạ, chuỗi chưa đóng, thiếu `;`, `)`, `}` ...): parser bỏ câu lệnh hỏng rồi đọc tiếp từ ranh giới câu lệnh kế tiếp. Nếu có lỗi cú pháp thì dừng sau bước này.
- Lỗi ngữ nghĩa (biến/hàm chưa khai báo, sai số tham số, trùng tên, truy xuất `private`, sai kiểu ở giá trị viết thẳng ...): được gom cho cả chương trình, mỗi câu lệnh báo tối đa một lỗi.
- Một lỗi có thể kéo theo lỗi phụ (ví dụ khai báo hỏng thì chỗ dùng biến đó báo "chưa khai báo"); hãy sửa từ trên xuống. Tối đa 100 lỗi được in.

## Cách hoạt động

```
src/lexer.cpp, parser.cpp   chữ -> token -> AST
src/gen.cpp, genexpr.cpp    AST -> mã máy x86 (i386 / x86_64)
src/asm.hpp                 bộ mã hoá lệnh x86 dùng chung cho hai kiến trúc
src/image.cpp               ghi ELF32, ELF64, Mach-O, mã máy thô
src/rt_core.inc, rt_io.inc  runtime viết bằng chính 2oLang (phương ngữ raw), biên dịch kèm mọi chương trình
```

Giá trị lúc chạy là một từ máy: bit thấp bằng 1 là số nguyên, `0` là `nil`, còn lại là con trỏ tới đối tượng trên heap (số thực, chuỗi, drive). Runtime gọi thẳng syscall của hệ điều hành.

## Giới hạn cần biết

- **Số nguyên:** 63 bit trên x86_64, **31 bit trên i386** (vượt quá thì tự chuyển sang số thực). Ví dụ `20!` ra số nguyên ở 64 bit nhưng ra `2.432902008e+18` ở 32 bit. Số thực từ `1e15` trở lên in dạng khoa học.
- **Bộ nhớ:** heap 256 MB cấp phát kiểu bump, **không có bộ thu gom rác**. Vòng lặp tạo hàng chục triệu chuỗi sẽ báo `lỗi: hết bộ nhớ`.
- **macOS:** Mach-O được sinh theo đúng định dạng (`llvm-objdump` đọc được) nhưng **chưa chạy thử trên máy Mac thật**; job `macos` trong CI sẽ chạy thử. Chỉ x86_64 (Mac Apple Silicon chạy được qua Rosetta nếu hệ điều hành chấp nhận).
- **`x86_64` mã máy thô** dùng syscall Linux và cần tự nạp vào bộ nhớ. **`i386`** là ảnh Multiboot chạy trên máy trần (xem mục trên).
- `float`, `double` và `long double` đều lưu bằng `double` 64 bit (chưa có `float` 32 bit hay `long double` 80 bit thật). `long` rộng bằng số nguyên của nền tảng (63 bit / 31 bit), chưa phải 64 bit đầy đủ trên mọi nền tảng.
- Phương thức của class được chọn lúc chạy theo lớp của đối tượng; trường được tra theo tên nên truy xuất chậm hơn biến thường. Chưa có hàm khởi tạo có tham số (`new()` không nhận đối số), chưa có kế thừa.

## Test

`make test` biên dịch và chạy mọi chương trình trong `tests/cases` (cả 32 và 64 bit) rồi so với `.out`, kiểm tra các thông báo lỗi trong `tests/errors`, kiểm tra các mục tiêu `x86_64`, `MacOS` biên dịch được, và "boot" thử ảnh `i386` trong trình giả lập x86 (`tests/baremetal`).

## Giấy phép

2oLang là phần mềm tự do, phát hành theo **Giấy phép Công cộng GNU phiên bản 3** (GPL-3.0-or-later). Toàn văn nằm trong file [LICENSE](LICENSE).

Giấy phép này áp dụng cho trình biên dịch. Chương trình `.2o` bạn viết và biên dịch ra vẫn thuộc về bạn; tuy vậy mỗi file thực thi đều chứa kèm runtime của 2oLang (`src/rt_core.inc`, `src/rt_io.inc`), nên hãy tự xem xét điều khoản GPL khi phân phối nó.
