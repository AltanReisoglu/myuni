# VMSim quiz: olası 18 soru ve her birinde ne yapacağın

Her soruda aynı düzen: **ne istiyor → mantık → BUL → YERİNE YAZ → dikkat.**
Kodlar `vmsim.c`'ye göre. Her soru temiz `vmsim.c` üzerinde tek başına uygulanır. Sınavdaki kural biraz farklı olabilir, önce cümleyi oku.

## Her soruda ilk ve son iş

```bash
cp vmsim.c yedek.c                    # başlamadan önce
# ... değişikliği yap, kaydet ...
gcc -Wall -O2 vmsim.c -o vmsim        # derle
./vmsim 3 2 LRU deneme.txt            # çalıştır, çıktıya bak
cp yedek.c vmsim.c                    # her şey bozulursa geri dön
```

Evde çalışırken `vmsim.c` yerine kopyasında yap (`cp vmsim.c prova.c`), o senin teslimin.

---

# choose_victim

## 1. MRU

**Ne istiyor:** En son kullanılan frame atılsın.

**Mantık:** LRU en eskiyi seçer. MRU en yeniyi: işareti çevir.

**Adım 1** (`choose_victim`, LRU dalı)

BUL:
```c
            if (frames[i].last_used < frames[victim].last_used) {
```
YERİNE YAZ:
```c
            if (frames[i].last_used > frames[victim].last_used) {
```

**Dikkat:** `./vmsim ... LRU` ile dene, değişen dal LRU dalı.

## 2. LIFO

**Ne istiyor:** En son yüklenen sayfa atılsın.

**Mantık:** FIFO en küçük `load_tick`. LIFO en büyük.

**Adım 1** (`choose_victim`, FIFO dalı)

BUL:
```c
            if (frames[i].load_tick < frames[victim].load_tick) {
```
YERİNE YAZ:
```c
            if (frames[i].load_tick > frames[victim].load_tick) {
```

**Dikkat:** MRU `last_used`'a bakar (kullanım), LIFO `load_tick`'e (yüklenme). Karıştırma.

## 3. LFU

**Ne istiyor:** En az kullanılan (erişim sayısı en küçük) frame atılsın.

**Mantık:** Sayaç yok, ekleyeceksin. 4 iş: **tanımla, sıfırla, artır, karşılaştır.**

**Adım 1** (`struct Frame`, `int ref;` satırını)

BUL:
```c
    int ref;            /* reference bit (CLOCK)                */
```
YERİNE YAZ:
```c
    int ref;            /* reference bit (CLOCK)                */
    long use_count;     /* LFU */
```

**Adım 2** (`load_page`)

BUL:
```c
    frames[f].ref = 0;
```
YERİNE YAZ:
```c
    frames[f].ref = 0;
    frames[f].use_count = 0;
```

**Adım 3** (`do_access`)

BUL:
```c
    frames[f].ref = 1;
```
YERİNE YAZ:
```c
    frames[f].ref = 1;
    frames[f].use_count++;
```

**Adım 4** (`choose_victim`, LRU dalı)

BUL:
```c
            if (frames[i].last_used < frames[victim].last_used) {
```
YERİNE YAZ:
```c
            if (frames[i].use_count < frames[victim].use_count) {
```

**Dikkat:** Sıfırlamayı unutursan yeni sayfa eski sayfanın sayacını miras alır.

## 4. LFU, eşitse LRU

**Ne istiyor:** En az kullanılan atılsın; sayılar eşitse en eski kullanılan.

**Mantık:** LFU ile aynı, sadece koşula `||` ile eşitlik durumu eklenir.

**Adım 1** (`struct Frame`, `int ref;` satırını)

BUL:
```c
    int ref;            /* reference bit (CLOCK)                */
```
YERİNE YAZ:
```c
    int ref;            /* reference bit (CLOCK)                */
    long use_count;     /* LFU */
```

**Adım 2** (`load_page`)

BUL:
```c
    frames[f].ref = 0;
```
YERİNE YAZ:
```c
    frames[f].ref = 0;
    frames[f].use_count = 0;
```

**Adım 3** (`do_access`)

BUL:
```c
    frames[f].ref = 1;
```
YERİNE YAZ:
```c
    frames[f].ref = 1;
    frames[f].use_count++;
```

**Adım 4** (`choose_victim`, LRU dalı)

BUL:
```c
            if (frames[i].last_used < frames[victim].last_used) {
```
YERİNE YAZ:
```c
            if (frames[i].use_count < frames[victim].use_count ||
                (frames[i].use_count == frames[victim].use_count &&
                 frames[i].last_used < frames[victim].last_used)) {
```

**Dikkat:** Kalıp: `a < b || (a == b && c < d)`. Her 'eşitse şuna bak' sorusu budur.

## 5. Önce temiz sayfa

**Ne istiyor:** Temiz sayfalar arasından LRU atılsın; hiç temiz yoksa normal LRU.

**Mantık:** Dirty bilgisi frame'de değil PTE'de. `get_pte` ile bak. Temiz (0) < kirli (1).

**Adım 1** (`choose_victim`, LRU dalı)

BUL:
```c
            if (frames[i].last_used < frames[victim].last_used) {
```
YERİNE YAZ:
```c
            int di = get_pte(frames[i].pid, frames[i].vpn, 0)->dirty;
            int dv = get_pte(frames[victim].pid, frames[victim].vpn, 0)->dirty;
            if (di < dv || (di == dv && frames[i].last_used < frames[victim].last_used)) {
```

**Dikkat:** `frames[i].dirty` diye bir şey YOK.

## 6. Enhanced second chance

**Ne istiyor:** CLOCK, ama önce (ref=0, dirty=0) aransın, sonra (ref=0, dirty=1).

**Mantık:** İki tur. 1. tur hiçbir biti değiştirmeden ref=0 ve temiz arar. 2. tur ref=0 arar, geçtiklerinin ref'ini siler. Bulunmazsa baştan.

**Adım 1** (`choose_victim`, CLOCK bloğu)

BUL:
```c
        while (frames[clock_hand].ref) {
            frames[clock_hand].ref = 0;
            clock_hand = (clock_hand + 1) % num_frames;
        }
        victim = clock_hand;
        clock_hand = (clock_hand + 1) % num_frames;
```
YERİNE YAZ:
```c
        int k, idx;
        victim = -1;
        while (victim < 0) {
            for (k = 0; k < num_frames && victim < 0; k++) {
                idx = (clock_hand + k) % num_frames;
                if (!frames[idx].ref &&
                    !get_pte(frames[idx].pid, frames[idx].vpn, 0)->dirty)
                    victim = idx;
            }
            for (k = 0; k < num_frames && victim < 0; k++) {
                idx = (clock_hand + k) % num_frames;
                if (!frames[idx].ref)
                    victim = idx;
                else
                    frames[idx].ref = 0;
            }
        }
        clock_hand = (victim + 1) % num_frames;
```

**Dikkat:** Bu en uzunu. `CLOCK` ile dene.

## 7. CLOCK, ibre ilerlemesin

**Ne istiyor:** Kurban seçildikten sonra ibre kurbanın üstünde kalsın.

**Mantık:** Sondaki ilerletme satırını sil.

**Adım 1** (`choose_victim`, CLOCK bloğunun sonu)

BUL:
```c
        victim = clock_hand;
        clock_hand = (clock_hand + 1) % num_frames;
```
YERİNE YAZ:
```c
        victim = clock_hand;
```

**Dikkat:** İki tane `clock_hand = ...` var. Döngünün İÇİNDEKİNE dokunma, sonsuz döngü olur.

## 8. Local replacement

**Ne istiyor:** Kurban, fault yapan process'in kendi frame'lerinden LRU ile seçilsin; hiç frame'i yoksa normal.

**Mantık:** `choose_victim` pid bilmiyor ve imzasını değiştirmek yasak. Yardımcı fonksiyon yaz, `handle_page_fault` onu çağırsın.

**Adım 1** (`handle_page_fault`'un hemen üstüne ekle)

BUL:
```c
int handle_page_fault(int pid, int vpn, FaultInfo *info)
{
```
YERİNE YAZ:
```c
int choose_victim_local(int pid)
{
    int i, victim = -1;
    for (i = 0; i < num_frames; i++) {
        if (frames[i].pid == pid &&
            (victim < 0 || frames[i].last_used < frames[victim].last_used))
            victim = i;
    }
    if (victim < 0)
        victim = choose_victim();
    return victim;
}

int handle_page_fault(int pid, int vpn, FaultInfo *info)
{
```

**Adım 2** (`handle_page_fault` içinde)

BUL:
```c
        f = choose_victim();
        evict_frame(f, info);
```
YERİNE YAZ:
```c
        f = choose_victim_local(pid);
        evict_frame(f, info);
```

**Dikkat:** Fonksiyon eklemek serbest (guide: "You may add helper functions").

---

# handle_page_fault

## 9. En büyük numaralı boş frame

**Ne istiyor:** Boş frame'lerden en büyük numaralısı kullanılsın.

**Mantık:** Döngüyü tersten çevir.

**Adım 1** (`find_free_frame`)

BUL:
```c
    for (i = 0; i < num_frames; i++) {
        if (!frames[i].used) {
```
YERİNE YAZ:
```c
    for (i = num_frames - 1; i >= 0; i--) {
        if (!frames[i].used) {
```

**Dikkat:** `i >= 0` olmalı, `i > 0` yazarsan frame 0 hiç kullanılmaz.

## 10. Process başına en fazla K frame

**Ne istiyor:** Bir process en fazla 2 frame tutsun. 2'si varken fault yaparsa boş frame olsa bile kendi LRU sayfasını atsın.

**Mantık:** Önce say: bu pid'in kaç frame'i var, en eskisi hangisi. Sınırdaysa onu at, değilse eski akış.

**Adım 1** (`handle_page_fault` içinde)

BUL:
```c
    int f = find_free_frame();
    if (f < 0) {
        f = choose_victim();
        evict_frame(f, info);
    }
```
YERİNE YAZ:
```c
    int i, f, mine = 0, own = -1;
    for (i = 0; i < num_frames; i++) {
        if (frames[i].used && frames[i].pid == pid) {
            mine++;
            if (own < 0 || frames[i].last_used < frames[own].last_used)
                own = i;
        }
    }
    if (mine >= 2) {                 /* K = 2 */
        f = own;
        evict_frame(f, info);
    } else {
        f = find_free_frame();
        if (f < 0) {
            f = choose_victim();
            evict_frame(f, info);
        }
    }
```

**Dikkat:** `frames[i].used` kontrolünü unutma: boş frame'de eski pid yazılı kalır.

## 11. Prefetch

**Ne istiyor:** Fault olunca, boş frame varsa bir sonraki sayfa (vpn+1) da yüklensin.

**Mantık:** Asıl sayfayı yükledikten SONRA üç şey sor: vpn+1 var mı (<256), zaten bellekte mi, boş frame var mı.

**Adım 1** (`handle_page_fault` sonu)

BUL:
```c
    load_page(pid, vpn, f);
    return f;
```
YERİNE YAZ:
```c
    load_page(pid, vpn, f);
    if (vpn + 1 < 256 && !get_pte(pid, vpn + 1, 1)->valid) {
        int g = find_free_frame();
        if (g >= 0)
            load_page(pid, vpn + 1, g);
    }
    return f;
```

**Dikkat:** `return f` asıl sayfanın frame'i kalmalı. Soruda 'fault sayılsın mı, TLB'ye girsin mi' yazıyor mu oku; burada ikisi de hayır.

## 12. Kirli yerine temizi at

**Ne istiyor:** Page fault'ta mümkünse temiz sayfa atılsın (write-back olmasın).

**Mantık:** Seçim işi `choose_victim`'de. Kod 'Önce temiz sayfa' ile birebir aynı.

**Adım 1** (`choose_victim`, LRU dalı)

BUL:
```c
            if (frames[i].last_used < frames[victim].last_used) {
```
YERİNE YAZ:
```c
            int di = get_pte(frames[i].pid, frames[i].vpn, 0)->dirty;
            int dv = get_pte(frames[victim].pid, frames[victim].vpn, 0)->dirty;
            if (di < dv || (di == dv && frames[i].last_used < frames[victim].last_used)) {
```

**Dikkat:** Soru 'page fault handler' dese bile değişecek yer onun çağırdığı fonksiyon olabilir.

---

# do_access

## 13. Write-through

**Ne istiyor:** Her yazma anında diske de gitsin, sayfa kirlenmesin.

**Mantık:** RAM'e yazıyorsun. Aynı değeri `backing`'e de yaz, `dirty = 1` satırını kaldır.

**Adım 1** (`do_access`, W dalı)

BUL:
```c
        get_pte(pid, vpn, 1)->dirty = 1; 
```
YERİNE YAZ:
```c
        backing[pid][vpn][offset] = (unsigned char)value;
```

**Dikkat:** Sonuç: çıktıda hiç `writeback` görmemelisin.

## 14. TLB'ye sadece PT-HIT'te ekle

**Ne istiyor:** Fault olan sayfa TLB'ye girmesin, sadece PT-HIT olan girsin.

**Mantık:** `tlb_insert`'i koşula al. Fault'ta `slot` -1 kalır, o yüzden `tlb[slot]` satırını da koru.

**Adım 1** (`do_access`)

BUL:
```c
        tlb_insert(pid, vpn, f);
        slot = tlb_lookup(pid, vpn);
```
YERİNE YAZ:
```c
        if (event == 1) {
            tlb_insert(pid, vpn, f);
            slot = tlb_lookup(pid, vpn);
        }
```

**Adım 2** (`do_access`, biraz aşağısı)

BUL:
```c
    tlb[slot].last_used = tick;
    pa =
```
YERİNE YAZ:
```c
    if (slot >= 0)
        tlb[slot].last_used = tick;
    pa =
```

**Dikkat:** `if (slot >= 0)` unutulursa `tlb[-1]`'e yazarsın.

## 15. LRU'ya sadece okumalar sayılsın

**Ne istiyor:** W erişimi frame'in son kullanım zamanını değiştirmesin.

**Mantık:** `last_used` güncellemesine `op` koşulu koy.

**Adım 1** (`do_access`)

BUL:
```c
    frames[f].last_used = tick;
    frames[f].ref = 1;
```
YERİNE YAZ:
```c
    if (op == 'R')
        frames[f].last_used = tick;
    frames[f].ref = 1;
```

**Dikkat:** `load_page` yüklerken `last_used = tick` yapmaya devam eder, ona dokunma.

## 16. Yeni sayfaya second chance yok

**Ne istiyor:** Fault ile gelen sayfanın ref biti 0 kalsın; sonraki erişimde 1 olsun.

**Mantık:** `load_page` zaten 0 yapıyor, `do_access` 1'e çeviriyor. Fault'ta (event 2) çevirme.

**Adım 1** (`do_access`)

BUL:
```c
    frames[f].ref = 1;
```
YERİNE YAZ:
```c
    if (event != 2)
        frames[f].ref = 1;
```

**Dikkat:** event: 0 = TLB-HIT, 1 = PT-HIT, 2 = FAULT. `CLOCK` ile dene.

---

# TLB

## 17. TLB FIFO

**Ne istiyor:** TLB doluysa en önce EKLENEN slot ezilsin.

**Mantık:** `tlb_insert` eklerken `last_used = tick` yapıyor. Hit'te güncellemezsen o alan 'eklenme zamanı' olur.

**Adım 1** (`do_access`, bu satırı sil)

BUL:
```c
    frames[f].ref = 1;
    tlb[slot].last_used = tick;
```
YERİNE YAZ:
```c
    frames[f].ref = 1;
```

**Dikkat:** `tlb_insert` içindeki `last_used = tick` kalacak. Sildiğin `do_access`'teki.

## 18. TLB MRU

**Ne istiyor:** TLB doluysa en son kullanılan slot ezilsin.

**Mantık:** İşareti çevir.

**Adım 1** (`tlb_insert`)

BUL:
```c
            if (tlb[i].last_used < tlb[slot].last_used) {
```
YERİNE YAZ:
```c
            if (tlb[i].last_used > tlb[slot].last_used) {
```

**Dikkat:** Frame politikasıyla ilgisi yok, `choose_victim`'e dokunma.

