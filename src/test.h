int testApp() {
  dry = true;
  wchar_t b[32];
  format(b, 3661);
  if (wcscmp(b, L"01:01:01"))
    return 11;
  mode = 1;
  I t = now();
  auto x = local(t);
  parts()[0] = x.tm_hour;
  parts()[1] = x.tm_min;
  parts()[2] = x.tm_sec;
  I d = nextTime(t) - t;
  if (d < 82800 || d > 90000)
    return 12;
  mode = 0;
  Bitmap image(440, 644);
  CLSID png = {
      0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
  {
    Graphics view(&image);
    g = &view;
    view.SetSmoothingMode(SmoothingModeAntiAlias);
    view.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    draw();
  }
  if (hit(200, 565) != 33)
    return 13;
  if (image.Save(L"preview.png", &png, nullptr) != Ok)
    return 14;
  click(25);
  click(33);
  if (!active || remaining() < 899 || remaining() > 900)
    return 15;
  click(41);
  if (remaining() < 1499 || remaining() > 1500)
    return 16;
  {
    Graphics view(&image);
    g = &view;
    draw();
  }
  if (hit(210, 520) != 43)
    return 17;
  click(43);
  if (active)
    return 18;
  for (action = 0; action < 6; action++)
    if (!perform())
      return 19;
  action = 0;
  begin();
  dueTick = GetTickCount64() + 5000;
  tick();
  if (!warning)
    return 20;
  dueTick = GetTickCount64();
  tick();
  if (active)
    return 21;
  mode = 2;
  begin();
  deadline = now();
  tick();
  if (!active || remaining() <= 0)
    return 22;
  deadline = now() - 120;
  tick(true);
  if (!warning || remaining() < 59)
    return 23;
  return 0;
}
