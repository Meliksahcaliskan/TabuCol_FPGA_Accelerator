# TabuCol parametreleri ve graph yapısı: çalışma notları

*Son güncelleme: 5 Kasım 2026*

## 1\. Amaç

Hertz \& de Werra tarzı TabuCol'ün iki parametresinin, yani **rep** (her iterasyonda örneklenen komşu sayısı) ve **tabu tenure** (sabit tabu listesi boyutu), graph instance'ının yapısal özellikleriyle ilişkili olup olmadığını araştırmak. İlişki varsa, yeni bir graph için parametreleri özelliklerinden tahmin etmek.

## 2\. Literatürden çıkanlar

|Kaynak|Bulgu|Not|
|-|-|-|
|Glover (1986), s. 543–546|Tabu listesi boyutu için en iyi değer yaklaşık 7. 5–9 arası iyi çalışıyor. 12'ye kadar çıkılabilmesi yalnızca bir personel çizelgeleme uygulaması için geçerli. Kanal yükü probleminde m ≤ 4 değerlerinde döngü (cycling) görülmüş, m = 5'te kaybolmuş.|Bulgular tamsayı programlama ve çizelgeleme problemlerinden, graph coloring'den değil.|
|Hertz \& de Werra (1987)|Parametreler \|T\|, rep ve nbmax. \|T\| = 7 değeri Glover'ın önerisine dayanarak alınmış.|7'yi graph coloring için ayrıca türetmemişler. Graph yapısına göre ayarlama incelenmemiş.|
|Galinier \& Hao (1999)|Dinamik tenure: d = L + λ·F(s), L ∈ \[0, 9], λ = 0.6. Komşuluğun tamamı taranıyor.|Bu sürümde rep yok.|
|Blöchliger \& Zufferey (2008)|Tenure'u arama sırasında ayarlayan reaktif şemalar.|Alternatif yaklaşım.|
|Chalupa (2018)|Tenure değerine bağlı keskin davranış geçişleri var. Geçişin yeri graph yapısına ve muhtemelen boyutuna bağlı.|**Araştırma sorusuna en yakın çalışma. Tam metin henüz okunmadı.**|
|Smith-Miles \& Lopes (2012)|Graph coloring için zorluğu ortaya koyan özellikler (§4.5). Aynı algoritmanın farklı parametre ayarlarını ayrı algoritmalar gibi ele alma önerisi (§5).|Metodolojik çerçeve için temel kaynak.|
|Smith-Miles vd. (2014)|Graph coloring heuristic'lerinin performansını instance özelliklerinden tahmin etme.|Kullanılan özellik listesi henüz kontrol edilmedi.|

**Araştırma boşluğu:** rep parametresini graph özellikleriyle ilişkilendiren bir çalışma bulamadım. Bu tek bir aramaya dayanıyor; Chalupa (2018) ve Smith-Miles vd. (2014)'e atıf yapan makalelere Google Scholar'da bakılarak doğrulanmalı.

## 3. Özellik çıkarımı

Defter: `tabucol\_graph\_features.ipynb`. Bir klasördeki `.edgelist` dosyalarını okuyup her graph için `graph\_features\_<aile>.csv` dosyasına bir satır yazıyor.

|Grup|Sütunlar|
|-|-|
|Temel|`n\_vertices`, `n\_edges`, `density`|
|Derece|`deg\_min`, `deg\_max`, `deg\_mean`, `deg\_std`, `deg\_cv`, `deg\_skew`|
|Bağlantılılık|`n\_components`, `n\_bridges`, `lap\_fiedler`|
|χ sınırları|`degeneracy`, `dsatur\_colors` (üst sınır), `clique\_lb` / `clique\_exact` (alt sınır), `bound\_gap`|
|Yerel yapı|`avg\_clustering`, `transitivity`|
|Spektral|`adj\_lambda\_max` (Wilf: χ ≤ λ\_max + 1), `lap\_fiedler`|
|k'ya bağlı|`k\_target`, `k\_over\_dsatur`, `k\_over\_clique`, `deg\_over\_2klnk`|
|Kayıt|`n\_known`, `spectral\_skipped`, `feature\_time\_s`|

**Uygulamada yapılan tercihler**

* Cheeger sabitinin kesin hesabı pratik olmadığı için yerine Fiedler değeri kullanıldı.
* Kesin maksimum clique yalnızca n ≤ 150 için hesaplanıyor. Daha büyük graph'larda greedy heuristic ile bir alt sınır bulunuyor.
* Clustering ve transitivity tek bir seyrek matris çarpımıyla hesaplanıyor. 1000 vertex'lik yoğun bir graph'ta süre yaklaşık 70 saniyeden 18 saniyeye indi.
* `p edge N M` satırı olmayan dosyalarda izole vertex'ler sayılmıyor. Bu durumda gerçek vertex sayısı `N\_OVERRIDE` sözlüğüyle veriliyor (le450 graph'larında bu yapıldı).
* `deg\_over\_2klnk` için kullanılan faz geçişi eşiği yalnızca rastgele G(n,p) graph'lar için asimptotik olarak kanıtlı.

## 4. İlk kümeleme sonuçları

**Veri:** 24 graph (DSJC 12, le450 8, flat 4) ve 17 özellik. Geniş aralıklı sütunlara `log1p` ve standardizasyon uygulandı, Ward hiyerarşik kümeleme ile k = 4 küme seçildi.

|Küme|Graph'lar|Ayırt edici özellik|
|-|-|-|
|0|DSJC125.1, DSJC250.1, DSJC500.1, DSJC1000.1|Seyrek (yoğunluk ≈ 0.10)|
|1|DSJC125.5/.9, DSJC250.5/.9, flat300\_20/26/28|Küçük-orta boyutlu ve yoğun|
|2|DSJC500.5/.9, DSJC1000.5/.9, flat1000\_76|Büyük ve yoğun|
|3|le450\_15a–d, le450\_25a–d|Yüksek derece heterojenliği (`deg\_cv` ≈ 0.43), küçük `bound\_gap`|

* Silhouette değerleri 0.36–0.43 arasında ve belirgin bir tepe yok. Ward ile KMeans arasındaki uyum (ARI) 0.89.
* PCA'da PC1 varyansın %68'ini, PC2 %17'sini açıklıyor.

**Değerlendirme**

1. **le450 ailesi temiz ayrılıyor.** Gömülü clique'ler heuristic tarafından tam bulunuyor (`clique\_lb` = 15 ve 25).
2. **PC1 pratikte "boyut × yoğunluk" ekseni.** Özelliklerin çoğu ölçekle birlikte büyüdüğü için aynı bilgi kümelemeye birçok kez giriyor.
3. **Küme 1 ile Küme 2 arasındaki ayrım doğal bir boşluk değil, bir boyut eşiği.** Bu yüzden DSJC250.5 ile DSJC250.9 aynı kümede, oysa yoğunlukları çok farklı.
4. **flat graph'lar aynı boyuttaki DSJC'lerden ayırt edilemiyor.** flat graph'lar gömülü, eşit renk sınıflı (equi-partite) yapıda ve literatüre göre en zor instance'lar arasında. Şu anki özellik seti bu farkı görmüyor. *(flat300\_28\_0'ın özel zorluğu doğrulanmalı.)*

## 5. Alınan kararlar

* **Ölçekten bağımsız özellik seti** ile kümeleme tekrarlanacak. Aday sütunlar: `density`, `deg\_cv`, `deg\_skew`, `avg\_clustering`, `transitivity`, `adj\_lambda\_max / deg\_mean`, `lap\_fiedler / deg\_mean`, `clique\_lb / dsatur\_colors`. Boyut (`n\_vertices`) ayrı tek bir sütun olarak tutulacak. Alternatif olarak, birbirine çok yakın sütunlardan (korelasyon > 0.95) biri atılabilir.
* **R ailesi** şimdilik kümelemeye dahil değil, çünkü yeterli sayıda R graph'ı yok.

## 6. Sonraki adımlar

### Pilot test (kısa vadede)

Amaç, her kümeden 1–2 graph seçip hızlıca genel bir fikir edinmek.

* Kümeler ölçekten bağımsız setle yeniden hesaplandıktan sonra graph'lar seçilecek. Her kümenin merkezine en yakın graph'ı seçmek, kümeyi en iyi temsil eden seçim olur.
* **Tenure aralığı:** 3 veya 4'ten başlayıp 10–12'ye kadar. Alt taraf daha önce hiç test edilmedi ve Glover'ın gözlemlediği döngü eşiğinin graph yapısına göre kayıp kaymadığını görmek için önemli.
* **rep:** 2–3 değer yeterli (örneğin 150, 350, 550), çünkü DSJC testinde etkisi tenure'dan zayıftı.
* **k:** flat ve le450 graph'larında bilinen χ değeri isimlerinde yazıyor (örneğin flat300\_20 → 20, le450\_15a → 15). `k / χ` oranı bu graph'larda kaydedilmeli.

### Tam test (sonra, paralel)

* Bütün instance'lar test edilecek, her (rep, tenure) çifti için en az 10 koşu yapılacak.
* Sonuçlar `instance` sütunu üzerinden özellik CSV'leriyle birleştirilecek.
* **Asıl doğrulama:** Aynı kümedeki graph'ların en iyi tenure değerleri birbirine benziyor mu? Benziyorsa kümeleme işe yarıyor. Benzemiyorsa farklı özelliklere ihtiyaç var.

## Referanslar

Künyeler kaynaklardan doğrulandı. "(S-M\&L'de)" ile işaretlenenler yalnızca Smith-Miles \& Lopes (2012) kaynakçasından alındı; orijinalleri açılmadı.

1. Glover, F. (1986). Future paths for integer programming and links to artificial intelligence. *Computers \& Operations Research*, 13(5), 533–549.
2. Hertz, A., \& de Werra, D. (1987). Using tabu search techniques for graph coloring. *Computing*, 39, 345–351. https://doi.org/10.1007/BF02239976
3. Galinier, P., \& Hao, J.-K. (1999). Hybrid evolutionary algorithms for graph coloring. *Journal of Combinatorial Optimization*, 3(4), 379–397.
4. Blöchliger, I., \& Zufferey, N. (2008). A graph coloring heuristic using partial solutions and a reactive tabu scheme. *Computers \& Operations Research*, 35(3), 960–975.
5. Chalupa, D. (2018). On transitions in the behaviour of tabu search algorithm TabuCol for graph colouring. *Journal of Experimental \& Theoretical Artificial Intelligence*, 30(1). https://doi.org/10.1080/0952813X.2017.1354082
6. Smith-Miles, K., \& Lopes, L. (2012). Measuring instance difficulty for combinatorial optimization problems. *Computers \& Operations Research*, 39, 875–889. https://doi.org/10.1016/j.cor.2011.07.006
7. Smith-Miles, K., Baatar, D., Wreford, B., \& Lewis, R. (2014). Towards objective measures of algorithm performance across instance space. *Computers \& Operations Research*, 45, 12–24. https://doi.org/10.1016/j.cor.2013.11.015
8. Rice, J. R. (1976). The algorithm selection problem. *Advances in Computers*, 65–118. (S-M\&L'de)
9. Krzakała, F., Pagnani, A., \& Weigt, M. (2004). Threshold values, stability analysis and high-q asymptotics for the coloring problem on random graphs. *Physical Review E*, 70(4), 046705. (S-M\&L'de)
10. Culberson, J. C., \& Luo, F. (1996). Exploring the k-colorable landscape with iterated greedy. *Second DIMACS Implementation Challenge*. (S-M\&L'de)
11. Eiben, A. E., van der Hauw, J. K., \& van Hemert, J. I. (1998). Graph coloring with adaptive evolutionary algorithms. *Journal of Heuristics*, 4(1), 25–46. (S-M\&L'de)
12. Beyrouthy, C., Burke, E. K., McCollum, B., McMullan, P., \& Parkes, A. J. (2008). Enrollment generators, clustering and chromatic numbers. *PATAT 2008*. (S-M\&L'de)

