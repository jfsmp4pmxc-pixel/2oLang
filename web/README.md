# 2oLang Web (nhánh `web-beta`)

Trình biên dịch 2oLang chạy **hoàn toàn trong trình duyệt**, sinh ra **WebAssembly** và chạy bằng engine Wasm của trình duyệt, kèm trình soạn thảo mã đầy đủ.

- **Bộ biên dịch** (`compiler/`) viết bằng C++17 *freestanding* (không libc/libc++, không exception) và biên dịch sang `dist/compiler.wasm` (~280 KB). Gồm lexer, parser, kiểm tra ngữ nghĩa và bộ sinh mã Wasm (ghi thẳng file nhị phân `.wasm`, không qua công cụ ngoài).
- **Runtime** (`runtime/rt.cpp`) → `dist/runtime.wasm` (~20 KB): số học, chuỗi, drive, đối tượng, định dạng số thực, nhập/xuất. Chương trình người dùng import bộ nhớ và các hàm của runtime.
- **Hiệu năng**: giá trị là NaN-boxing 64-bit (số thực không cấp phát, số nguyên không cấp phát). Phép `+ - * %` và so sánh trên số nguyên/số thực được sinh *inline* trong module người dùng (engine Wasm tự inline/JIT); điều kiện `if`/`while` biên dịch thẳng sang `i32`. Ví dụ: `fib(35)` + vòng lặp 1e8 + 2e7 phép tính số thực chạy chưa tới 2 giây.
- **Trình soạn thảo** (`js/editor.js`, viết tay, không phụ thuộc thư viện): tô màu cú pháp, số dòng, kiểm tra lỗi liên tục (gạch chân + danh sách "Vấn đề"), tự thụt lề, tự đóng ngoặc/nháy, gợi ý mã + snippet, tìm/thay (regex), đến dòng, comment, nhân đôi/di chuyển dòng, nhiều file/tab (`#import`), kéo thả `.2o`, lưu tự động (localStorage), chia sẻ qua liên kết, tải `.wasm`, giao diện sáng/tối, ví dụ có sẵn.
- **Terminal** (`js/terminal.js`): hiểu các dãy ANSI mà runtime phát ra (màu, `system.console.clear`, `cursor.move`, ẩn/hiện con trỏ). Chương trình chạy trong Web Worker; `input` chặn bằng `SharedArrayBuffer` + `Atomics.wait`.

## Chạy thử

Không cần build lại (file `dist/*.wasm` đã được commit). Chỉ cần một web server tĩnh:

```sh
cd web && python3 -m http.server 8000   # rồi mở http://localhost:8000
```

`input` tương tác cần trang "cross-origin isolated". Trang tự đăng ký `coi-sw.js` (service worker thêm COOP/COEP) nên chạy được cả trên GitHub Pages; nếu trình duyệt không hỗ trợ, ô "stdin" sẽ hiện ra để nhập sẵn dữ liệu.

## Build và test

Cần `clang` (target wasm32) và `wasm-ld`:

```sh
web/build.sh            # tạo web/dist/compiler.wasm và runtime.wasm
node web/tools/test.js  # chạy tests/cases + tests/errors + ví dụ qua đường Wasm (từ gốc repo)
node web/tools/run.js file.2o [stdin.txt]   # chạy một file bằng Node
```

## Khác biệt so với bản native (x86)

- **Số nguyên 48 bit** (`±1,4·10¹⁴`); vượt quá sẽ chuyển thành số thực (native: 63/31 bit). `long` cũng chỉ 48 bit; `long double` = `double`.
- **Không có GC**: bộ nhớ chỉ cấp phát thêm (bump allocator, tối đa 1 GB); chương trình chạy rất lâu và tạo nhiều chuỗi sẽ hết bộ nhớ → `lỗi: hết bộ nhớ`.
- Gọi phương thức trên *mọi* đối tượng (`SinhNhat();`) tính lại tham số cho từng đối tượng, như bản native.
- Màu/xoá màn hình luôn được phát ra (terminal web luôn hỗ trợ ANSI); `test.js` bỏ các dãy này trước khi so với `.out`.
- Đệ quy quá sâu → `lỗi: tràn ngăn xếp`.
