import unittest
from android_abi import lower


START = '''  %s = alloca i64, align 8
  call void @llvm.va_start.p0(ptr %s)
  %v = load i64, ptr %s, align 8
  %w = trunc i64 %v to i32
  store i32 48, ptr %ap, align 4
  %a = getelementptr i8, ptr %ap, i32 4
  store i32 176, ptr %a, align 4
  %b = getelementptr i8, ptr %ap, i32 8
  store i32 %w, ptr %b, align 4
  %c = getelementptr i8, ptr %ap, i32 12
  store i32 0, ptr %c, align 4
'''


class AndroidABI(unittest.TestCase):
    def test_native_va_list_preserves_both_register_classes_and_stack(self):
        result = lower(START)
        self.assertIn('alloca [32 x i8]', result)
        self.assertIn('alloca [192 x i8]', result)
        self.assertIn('add i32 %s.androidgo, 64', result)
        self.assertIn('add i32 %s.androidfo, 192', result)
        self.assertIn('ptrtoint ptr %s.androidstack to i32', result)
        self.assertEqual(result.count('call void @llvm.memcpy.p0.p0.i32'), 2)
        self.assertNotIn('store i32 48', result)

    def test_only_va_arg_register_bounds_change(self):
        original = '  %fits_in_gp17 = icmp ule i32 %gp_offset16, 40\n  %fits_in_fp = icmp ule i32 %fp_offset, 160\n  %other = icmp ule i32 %n, 40\n'
        self.assertEqual(lower(original), original.replace('%gp_offset16, 40', '%gp_offset16, 56').replace('%fp_offset, 160', '%fp_offset, 176'))

    def test_unknown_va_start_fails_instead_of_generating_unsafe_code(self):
        with self.assertRaises(ValueError): lower('  call void @llvm.va_start.p0(ptr %ap)')
        with self.assertRaises(ValueError): lower(START.replace('store i32 48', 'store i32 32'))

    def test_non_variadic_ir_is_unchanged(self):
        source = 'define i32 @f() {\n  ret i32 40\n}\n'
        self.assertEqual(lower(source), source)


if __name__ == '__main__':
    unittest.main()
