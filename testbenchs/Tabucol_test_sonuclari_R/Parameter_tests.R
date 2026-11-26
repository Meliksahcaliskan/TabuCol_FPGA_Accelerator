#install.packages("tidyverse")

library(tidyverse)
library(glue)

Rep_150_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core9.csv")
Rep_200_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core8.csv")
Rep_250_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core1.csv")
Rep_300_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core2.csv")
Rep_350_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core3.csv")
Rep_400_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core4.csv")
Rep_450_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core5.csv")
Rep_500_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core6.csv")
Rep_550_single <- read_csv("../DSJC/DSJC250.5_parametre_testleri/single_test_core7.csv")


parametre_testleri_single <- bind_rows(
  Rep_150_single |> arrange(Tabu_tenure),
  Rep_200_single |> arrange(Tabu_tenure),
  Rep_250_single |> arrange(Tabu_tenure),
  Rep_300_single |> arrange(Tabu_tenure),
  Rep_350_single |> arrange(Tabu_tenure),
  Rep_400_single |> arrange(Tabu_tenure),
  Rep_450_single |> arrange(Tabu_tenure),
  Rep_500_single |> arrange(Tabu_tenure),
  Rep_550_single |> arrange(Tabu_tenure),
)

write.csv(parametre_testleri_single, "DSJC_parametre_testleri_single.csv")

testbench <- data.frame(
  klasor = c("DSJC", "DSJC", "DSJC", "DSJC", "DSJC", "flat", "le", "le", "le", "le"),
  ad     = c("DSJC125.1", "DSJC125.5", "DSJC125.9", "DSJC250.1", "DSJC250.9",
             "flat300_20_0", "le450_15a", "le450_15b", "le450_25a", "le450_25b")
)


oku <- function(klasor, ad) {
  yol <- glue("../{klasor}/{ad}_parametre_testleri/")
  read.csv(glue("{yol}multi_test.csv")) |>  
    mutate(data = ad) |> 
    filter(Fs == 0)
}


multi_parameter_tests <- setNames(
  Map(oku, testbench$klasor, testbench$ad),
  testbench$ad
) 


Instance_test <- data.frame(
  core = c("1", "2", "3", "4", "5", "6", "7", "8", "9")
)

Read_Instance <- function(core) {
  yol <- glue("../DSJC/DSJC500.5_parametre_testleri/")
  read.csv(glue("{yol}multi_test_core{core}.csv")) |>  
  mutate(Data = "DSJC500.5")
}

multi_parameter_tests_DSJC500_5 <- bind_rows(
    setNames(
      Map(Read_Instance, Instance_test$core),
      Instance_test$rep
    )
)

multi_parameter_tests <- bind_rows(
  multi_parameter_tests_DSJC500_1,
  multi_parameter_tests_DSJC500_5
)

best_parameters <- multi_parameter_tests_DSJC500_1 |> 
  filter(Fs == 0) |> 
  filter(Solve_time_avg == min(Solve_time_avg)) |> 
  print()

write_csv(multi_parameter_tests, "Tables/Hard_Instance_Multi_parameter_tests.csv")

Hard_Instance_Multi_parameter_tests <- read.csv("Tables/Hard_Instance_Multi_parameter_tests.csv")

best_parameters <- read_csv("Tables/Best_parameters.csv")

names(best_parameters)

best_parameters <- best_parameters |> 
  select(-...1) |> 
  bind_rows(
    Hard_Instance_Multi_parameter_tests |> 
      filter(Data == "DSJC500.5") |> 
      filter(Solve_time_avg == min(Solve_time_avg)) |> 
      mutate(K = 126)
      
  )

best_parameters |> 
  select(-...1) |> 
  bind_rows(
    Hard_Instance_Multi_parameter_tests |> 
      filter(Data == "DSJC500.5") |> 
      select(-Data) |>
      filter(Solve_time_avg == min(Solve_time_avg)) |> 
      mutate(K = 49, data = "DSJC500.5") |> 
      mutate(Date = ymd_hms(Date))
  ) |> 
  mutate(Data = data) |> 
  select(-data) |> 
  write.csv("Tables/Best_parameters.csv", row.names = FALSE)

str(Hard_Instance_Multi_parameter_tests |>  filter(Data == "DSJC500.5") |>  mutate(Date = ymd_hms(Date)))
str(best_parameters)

Hard_Instance_Multi_parameter_tests |> 
  filter(Data == "DSJC500.5") |> 
  filter(Solve_time_avg == min(Solve_time_avg)) |> 
  mutate(K = 126) |> 
  mutate(Data = ymd_hms(Date)) |> 
  print()

names(Hard_Instance_Multi_parameter_tests)


for (i in 3:11) {
  parametre_testleri_single |>
    filter(Rep == i*50) |> 
    group_by(Tabu_tenure) |>  
    summarise(
      Avg_Fs = mean(Fs, na.rm = TRUE),
      min  = min(Fs, na.rm = TRUE),
      max  = max(Fs, na.rm = TRUE),
      fs_num = sum(Fs == 0, na.rm = TRUE),
      .groups = "drop"
    ) |>
    plot_tabu_performance_with_range(
      x_col    = Tabu_tenure,
      y_col    = Avg_Fs,
      ymin_col = min,
      ymax_col = max,
      fs_num   = fs_num,
      filename = glue("plots/DSJC250.5/Tabu_Tenure/Fs/DSJC250.5_Fs_performance_{i*50}_Rep.png"),
      title    = glue("DSJC250.5 Graph — Tabu Tenure / Fs Performance - w/Rep {i*50}"),
      subtitle = "Tabu Tenure / Solved Fs Result Performance Curve"
    )  
}


source("plot_tabu_performance.R")

multi_parameter_tests$DSJC125.1 |>
  filter(Rep == 10) |> 
  plot_tabu_performance_with_range(
    x_col = Tabu_tenure,
    y_col = Solve_time_avg,
    ymin_col = Solve_time_min,
    ymax_col = Solve_time_max,
    fs_num = Fs,
    title = "DSJC125.1 Graph - 10 Rep",
    subtitle = "Tabu Tenure / Avg Solve Time Performance Curve",
    filename = "plots/DSJC125.1_Performance_test_rep_10.png"
  )


names(multi_parameter_tests)

print(multi_parameter_tests$DSJC125.1 |> 
        filter(Solve_time_avg == min(Solve_time_avg)))


library(ggplot2)
library(dplyr)
library(rlang)

best_parameters <- bind_rows(multi_parameter_tests) |> 
  group_by(data) |> 
  filter(Solve_time_avg == min(Solve_time_avg)) |> 
  ungroup()

print(best_parameters)

best_parameters <- best_parameters |>  bind_rows(
  multi_parameter_tests_DSJC500_1 |> 
    filter(Fs == 0) |> 
    filter(Solve_time_avg == min(Solve_time_avg)) |> 
    mutate(data = "DSJC500.1") |> 
    select(-Data)    
    
)
best_parameters <- read_csv("Tables/Best_parameters.csv")

best_parameters <- best_parameters |> 
  mutate(K = K_numbers)

K_numbers = c(5,17,44,8,72,20,15,15,25,25,12)

write.csv(best_parameters, "Tables/Best_parameters.csv")

Hard_Instance_Multi_parameter_tests |> 
  mutate(Date = ymd_hms(Date)) |> 
  print()

source("plot_tabu_performance_by_group.R")

plot_tabu_performance_by_group(
  df = test_results_combined,
  x_col = Tabu_tenure,
  y_col = Fs,
  group_col = Rep,
  filename = "plots/DSJC250.5/DSJC250.5_performance_comparison.png"
)
