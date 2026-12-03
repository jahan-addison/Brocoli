main() {
  auto a, b;
  a = 12;
  b = 10;
  if (a > 5)
    b = 8;
  b = 5;
  while (b > 4) {
    a--;
    b--;
  }
  printf("%d and %d", a, b);
}
