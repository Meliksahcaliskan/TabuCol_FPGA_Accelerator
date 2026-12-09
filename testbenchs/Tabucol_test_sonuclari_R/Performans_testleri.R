library(tidyverse)

library(glue)

testbench <- data.frame(
  klasor = c("DSJC", "DSJC", "DSJC", "DSJC", "DSJC", "DSJC","flat", "le", "le", "le", "le"),
  ad     = c("DSJC125.1", "DSJC125.5", "DSJC125.9", "DSJC250.1", "DSJC250.9", "DSJC500.1",
             "flat300_20_0", "le450_15a", "le450_15b", "le450_25a", "le450_25b")
)

oku <- function(klasor, ad) {
  yol <- glue("../{klasor}/Karşılaştırma_testleri/{ad}/")
  bind_rows(
    read.csv(glue("{yol}head_multi.csv")) |>  mutate(algorithm = "head", data = ad),
    read.csv(glue("{yol}coloringutility_multi.csv")) |>  mutate(algorithm = "coloringutility", data = ad),
    read.csv(glue("{yol}gcp_ahead_multi.csv")) |>  mutate(algorithm = "gcp_ahead", data = ad),
    read.csv(glue("{yol}gcol_multi.csv")) |>  mutate(algorithm = "gcol", data = ad)
  )
}


multi_performans_tests <- setNames(
  Map(oku, testbench$klasor, testbench$ad),
  testbench$ad
)

summary(ready_single_performans)

names(single_performans_tests)

ready_multi_performans <- multi_performans_tests |> 
  bind_rows()


write.csv(ready_multi_performans, "Tables/Dynamic_Implementation_Performance_tests_multi.csv")

ready_single_performans <- read.csv("Tables/Dynamic_Implementation_Performance_tests.csv")

view(ready_single_performans)

view(ready_single_performans[["DSJC125.5"]])


source("plot_tabu_performance.R")
source("plot_tabu_performance_by_group.R")

ready_single_performans |>
  group_by(data, algorithm) |>
  summarise(Avg_iter_time = mean(end_iter, na.rm = TRUE), .groups = "drop") |> 
  plot_tabu_performance_by_group(
    x_col     = data,
    y_col     = Avg_iter_time,
    group_col = algorithm,
    x_angle   = 45,
    y_trans   = "sqrt",
    title     = "Testbench Performans Karşılaştırması — Dynamic Tenure",
    subtitle  = "Testbench / Average Iterasyon Sayısı",
    filename  = "Performans_Testleri/Testbench_Avg_Iter_Count_Dynamic_Tenure.png"
  ) 


testbench_ratio_labels <- testbench_summary |>
  pivot_wider(names_from = mode, values_from = Avg_Solve_time) |>
  mutate(
    ratio       = round(C / bitbase, 2),
    ratio_label = ifelse(is.finite(ratio), paste0("×", ratio), "—"),
    label_y     = pmax(C, bitbase, na.rm = TRUE)
  ) |>
  select(data, ratio_label, label_y)

  
