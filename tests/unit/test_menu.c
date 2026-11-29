/* Unit test cho menu CLI quản lý vườn (tách stdin/stdout bằng file tạm). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define RMDIR(p) _rmdir(p)
#else
#include <unistd.h>
#define RMDIR(p) rmdir(p)
#endif

#include "menu.h"
#include "minitest.h"

static void cleanup_dir(const char *dir) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, APPID_FILENAME);
    remove(path);
    snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    remove(path);
    snprintf(path, sizeof path, "%s/%s.tmp", dir, GARDEN_FILENAME);
    remove(path);
    RMDIR(dir);
}

static void run_script(const char *dir, const char *input_script,
                       char *out_buf, size_t out_sz, menu_t *m_out) {
    const char *in_file = "test_menu_in.tmp";
    const char *out_file = "test_menu_out.tmp";
    FILE *fin, *fout;
    menu_t m;
    size_t n;

    fin = fopen(in_file, "w");
    ASSERT_NOT_NULL(fin);
    fputs(input_script, fin);
    fclose(fin);

    fin = fopen(in_file, "r");
    fout = fopen(out_file, "w");
    ASSERT_NOT_NULL(fin);
    ASSERT_NOT_NULL(fout);

    ASSERT_EQ_INT(0, menu_init(&m, dir, fin, fout));
    ASSERT_EQ_INT(0, menu_run(&m));

    fclose(fin);
    fclose(fout);

    fout = fopen(out_file, "r");
    ASSERT_NOT_NULL(fout);
    n = fread(out_buf, 1, out_sz - 1, fout);
    out_buf[n] = '\0';
    fclose(fout);

    remove(in_file);
    remove(out_file);
    if (m_out != NULL) {
        *m_out = m;
    }
}

static void test_garden_crud_and_persistence_via_menu(void) {
    const char *dir = "test_menu_data.tmp";
    char out[8192];
    menu_t m1, m2;

    cleanup_dir(dir);

    /*
     * Kịch bản:
     *   - Vào Quản lý vườn (1) -> Liệt kê khi rỗng (1)
     *   - Thêm vườn #1 (3): "Vườn Sân Thượng", "Cải ngọt", "25.5", "Tưới sáng"
     *   - Thêm vườn #2 (3): "Vườn Ban Công", "Dâu tây", "12.0", ""
     *   - Liệt kê (1) -> Xem chi tiết vườn #1 (2 -> 1)
     *   - Sửa vườn #1 (4 -> 1): "Vườn Sân Thượng Mới", "Xà lách", "30.0", "Đã sửa"
     *   - Chọn vườn #1 làm việc (6 -> 1) -> Xem chi tiết mặc định (2 -> "")
     *   - Xóa vườn #2 (5 -> 2)
     *   - Quay lại (0) -> Thoát (0)
     */
    run_script(dir,
               "1\n"
               "1\n"
               "3\nVườn Sân Thượng\nCải ngọt\n25.5\nTưới sáng\n"
               "3\nVườn Ban Công\nDâu tây\n12.0\n\n"
               "1\n"
               "2\n1\n"
               "4\n1\nVườn Sân Thượng Mới\nXà lách\n30.0\nĐã sửa\n"
               "6\n1\n"
               "2\n\n"
               "5\n2\n"
               "0\n"
               "0\n",
               out, sizeof out, &m1);

    ASSERT_EQ_INT(1, m1.gardens.count);
    ASSERT_EQ_INT(1, m1.current_garden_id);
    ASSERT_STR_EQ("Vườn Sân Thượng Mới", m1.gardens.items[0].name);
    ASSERT_STR_EQ("Xà lách", m1.gardens.items[0].crop);
    ASSERT_NEAR(30.0, m1.gardens.items[0].area, 1e-6);
    ASSERT_TRUE(strstr(out, "Đã thêm vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "Đã cập nhật vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "Đã xóa vườn #2") != NULL);
    ASSERT_TRUE(strstr(out, "Tạm biệt.") != NULL);

    /* Khởi chạy lần 2 trên cùng thư mục: phải tự đọc lại cùng app_id và vườn đã lưu */
    run_script(dir, "1\n1\n0\n0\n", out, sizeof out, &m2);
    ASSERT_STR_EQ(m1.app_id, m2.app_id);
    ASSERT_EQ_INT(1, m2.gardens.count);
    ASSERT_STR_EQ("Vườn Sân Thượng Mới", m2.gardens.items[0].name);

    cleanup_dir(dir);
}

static void test_invalid_inputs_do_not_exit_app(void) {
    const char *dir = "test_menu_invalid.tmp";
    char path[256];
    FILE *fp;
    char out[8192];
    menu_t m;

    cleanup_dir(dir);

    /* Tạo file gardens.txt hỏng trước để kiểm tra menu_init tự phục hồi */
    ASSERT_EQ_INT(0, menu_init(&m, dir, stdin, stdout));
    snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp);
    fputs("corrupted_line_outside_block\n", fp);
    fclose(fp);

    /*
     * Kịch bản nhập sai liên tiếp:
     *   - Chọn "99" và "abc" ở menu chính
     *   - Chọn "2" và "3" ở menu chính
     *   - Vào Quản lý vườn (1):
     *       + Chọn "9" (lựa chọn lạ)
     *       + Xem chi tiết với ID chữ "xyz" và ID không tồn tại "99"
     *       + Thêm vườn với diện tích âm "-5" và tên rỗng ""
     *       + Sửa vườn không tồn tại "88", và sửa vườn hợp lệ nhưng diện tích sai "abc"
     *       + Xóa vườn không tồn tại "77"
     *       + Chọn vườn không tồn tại "66"
     *       + Sau tất cả các lỗi trên, thêm 1 vườn hợp lệ -> ứng dụng vẫn chạy và thêm được!
     */
    run_script(dir,
               "99\n"
               "abc\n"
               "2\n"
               "3\n"
               "1\n"
               "9\n"
               "2\nxyz\n"
               "2\n99\n"
               "3\nVườn Lỗi\nCây\n-5\n\n"
               "3\n\nCây\n10\n\n"
               "4\n88\n"
               "5\n77\n"
               "6\n66\n"
               "3\nVườn Hợp Lệ\nCà chua\n18.5\nOK\n"
               "4\n1\nTên\nCây\nabc\n\n"
               "0\n"
               "0\n",
               out, sizeof out, &m);

    ASSERT_EQ_INT(1, m.gardens.count);
    ASSERT_STR_EQ("Vườn Hợp Lệ", m.gardens.items[0].name);
    ASSERT_TRUE(strstr(out, "Cảnh báo: file gardens.txt bị lỗi") != NULL);
    ASSERT_TRUE(strstr(out, "Lựa chọn không hợp lệ") != NULL);
    ASSERT_TRUE(strstr(out, "Lỗi: diện tích phải là số dương") != NULL);

    /* Kiểm tra các tham số API NULL / cấu hình mạng */
    ASSERT_EQ_INT(-1, menu_init(NULL, dir, stdin, stdout));
    ASSERT_EQ_INT(-1, menu_set_net_config(NULL, "127.0.0.1", 9999, 100, 100));
    ASSERT_EQ_INT(0, menu_set_net_config(&m, "127.0.0.1", 9998, 500, 2000));
    ASSERT_STR_EQ("127.0.0.1", m.scan_host);
    ASSERT_EQ_INT(9998, m.scan_port);
    ASSERT_NULL(menu_current_garden(NULL));
    ASSERT_EQ_INT(-1, menu_manage_gardens(NULL));
    ASSERT_EQ_INT(-1, menu_run(NULL));

    cleanup_dir(dir);
}

int main(void) {
    printf("test_menu\n");
    RUN_TEST(test_garden_crud_and_persistence_via_menu);
    RUN_TEST(test_invalid_inputs_do_not_exit_app);
    return MT_SUMMARY();
}
