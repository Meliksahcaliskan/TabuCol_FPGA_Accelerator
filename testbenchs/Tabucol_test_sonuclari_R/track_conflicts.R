library(tidyverse)
library(glue)
library(ggplot2)


add_graph <- function(new_df, graph_name, graph_ozet, graph_density) {
  st <- boxplot.stats(new_df$Conflict)$stats
  
  yeni_ozet <- tibble(
    graph = graph_name,
    min_Vc = st[1],
    q1 = st[2],
    median_Vc = st[3],
    q3 = st[4],
    max_Vc = st[5]
  )
  
  d <- density(
    new_df$Conflict,
    bw = 1.2,
    from = min(conflict_track$Conflict),
    to = max(conflict_track$Conflict)
  )
  
  yeni_density <- tibble(
    Graphs = graph_name,
    conflict_vertices = d$x,
    violinwidth = d$y / max(d$y)
  )
  
  list(
    ozet = bind_rows(graph_ozet, yeni_ozet),
    density = bind_rows(graph_density, yeni_density)
  )
}



graph_ozet <- tibble()
graph_density <- tibble()


conflict_track <- read.csv("../../Software_part/Coloring_Utility/fs_track.csv") 

sonuc <- add_graph(conflict_track, "le450_25b", graph_ozet, graph_density)
graph_ozet <- sonuc$ozet
graph_density <- sonuc$density


head(conflict_track)

gruplar <- unique(graph_ozet$graph)


keyword <- "le"

plot_ozet <- graph_ozet |> 
  #filter(grepl(keyword, graph)) |> 
  mutate(x_num = as.numeric(factor(graph, levels = gruplar)))

plot_polygon <- graph_density |> 
  #filter(grepl(keyword, Graphs)) |> 
  mutate(x_num = as.numeric(factor(Graphs, levels = gruplar))) |> 
  group_by(Graphs) |> 
  arrange(conflict_vertices) |> 
  reframe(
    x = c(x_num - (violinwidth * 0.4),rev(x_num + (violinwidth * 0.4))),
    y = c(conflict_vertices, rev(conflict_vertices))
  )

print(quartiles)

write_csv(graph_ozet, "Tables/graph_ozet.csv")
write.csv(graph_density, "Tables/graph_density.csv")

library(ggplot2)

# Tema parametreleri (fonksiyon dışındaysanız doğrudan tanımlayın)
x_angle <- 45
title <- "Conflict Vertices Distribution by Graph"
subtitle <- "Violin density and summary quartiles across benchmark instances"

ggplot() +
  geom_polygon(
    data = plot_polygon,
    aes(x = x, y = y, group = Graphs, fill = Graphs),
    alpha = 0.45,
    color = "#cdd6f4",
    linewidth = 0.4
  ) +
  geom_boxplot(
    data = plot_ozet,
    aes(x = x_num, ymin = min_Vc, lower = q1, middle = median_Vc, upper = q3, ymax = max_Vc, group = graph),
    stat = "identity",
    fill = "#1e1e2e",
    color = "#00ff88",
    linewidth = 0.6,
    width = 0.14
  ) +
  scale_x_continuous(breaks = seq_along(gruplar), labels = gruplar) +
  # scale_y_continuous(trans = scales::pseudo_log_trans(base = 10), breaks = c(0, 5, 10, 20, 50, 100, 250, 500)) +
  labs(
    title = title,
    subtitle = subtitle,
    x = "Graphs",
    y = "Conflict Vertices",
    fill = "Graph"
  ) +
  theme_minimal(base_family = "sans") +
  theme(
    plot.background = element_rect(fill = "#1e1e2e", color = NA),
    panel.background = element_rect(fill = "#181825", color = NA),
    panel.grid.major = element_line(color = "#313244", linewidth = 0.4),
    panel.grid.minor = element_blank(),
    text = element_text(color = "#cdd6f4"),
    axis.text = element_text(color = "#bac2de"),
    axis.title = element_text(color = "#cdd6f4", face = "bold"),
    plot.title = element_text(color = "#00ff88", face = "bold", size = 13),
    plot.subtitle = element_text(color = "#a6adc8", size = 10),
    plot.margin = margin(t = 15, r = 30, b = 15, l = 20),
    
    axis.text.x = element_text(angle = x_angle, hjust = if (x_angle > 0) 1 else 0.5),
    
    # Legend customization
    legend.position = "top",
    legend.background = element_rect(fill = "#181825", color = NA),
    legend.key = element_rect(fill = "#181825", color = NA),
    legend.text = element_text(color = "#cdd6f4"),
    legend.title = element_text(color = "#00ff88", face = "bold")
  )



################################################################################
x_angle <- 45

conflict_track <- read.csv("../../Software_part/Coloring_Utility/fs_track.csv") 

iters <- c(1:length(conflict_track$Conflict))

length(conflict_track$Conflict)

window <- 1
K <- 20
graph <- "flat300_20_0"
start <- conflict_track$Conflict[1]


grouped <- conflict_track |>
  mutate(iter = iters) |> 
  #filter(Conflict < 83) |> 
  mutate(bin = (iter - 1) %/% window) |> 
  group_by(bin) |> 
  summarise(iter = mean(iters), ort = mean(Conflict),
            alt = min(Conflict), ust = max(Conflict), .groups = "drop")

if (conflict_track$Conflict[1] != max(grouped$ust)) {
  delta <- max(grouped$ust) - conflict_track$Conflict[1]
  msg <- glue("Starting point : {start}.\nNot the highest. {delta} conflict lower")
}else {
  msg <- glue("Starting point : {start}.\nThe highest")
} 




msg <- glue("Saturation point : {grouped$ust[1]}")
shift <- 0.15 * diff(range(grouped$bin))

p <- grouped |> 
  ggplot(aes(x = bin, y = ort)) +
  geom_ribbon(aes(ymin = alt, ymax = ust), alpha = 0.2, color = NA, fill = "white") +
  geom_line(  color = "white") +
  ###########################  Starting Point  ##############################
  annotate("point", x = grouped$bin[1], y = grouped$ust[1], colour = "red", size = 3)+
  annotate("label", x = shift, y = grouped$ust[1]+10, label = msg, hjust = 0, 
           colour = "white",
           fill = "gray20",
           label.padding = unit(0.3, "lines"),
           label.r = unit(0.15, "lines"))+
  ###########################  Ending Point  ##############################
  annotate("point", x = tail(grouped$bin, 1), y = tail(grouped$alt, 1), colour = "red", size = 3)+
  annotate("label", x = tail(grouped$bin, 1)-(shift/2), y = tail(grouped$alt, 1), label = glue("Ending point: {tail(grouped$alt, 1)}"), 
           hjust = 0.90, 
           colour = "white",
           fill = "gray20",
           label.padding = unit(0.3, "lines"),
           label.r = unit(0.15, "lines"))+
  ########################################################################
  scale_color_manual(values = c("#00adb5", "#ff007f", "#00ff88", "#f9e2af", "#cba6f7", "#89b4fa")) +
  scale_fill_manual(values = c("#00adb5", "#ff007f", "#00ff88", "#f9e2af", "#cba6f7", "#89b4fa")) +
  scale_x_continuous(labels = scales::label_comma())+
  scale_y_continuous(limits = c(0,350))+
  labs(
    title = glue("{graph} conflict_vertices per iteration bin"),
    #subtitle = glue("Window size : {window} | Color number : {K} | Conflict < 83"),
    subtitle = glue("Window size : {window} | Color number : {K}"),
    x = "Iteration bin",
    y = "Conflict Vertex count"
  )+
  theme_minimal(base_family = "sans")+
  theme(
    plot.background = element_rect(fill = "#1e1e2e", color = NA),
    panel.background = element_rect(fill = "#181825", color = NA),
    panel.grid.minor = element_blank(),
    panel.grid.major = element_line(color = "#313244", linewidth = 0.4) ,
    text = element_text(color = "#cdd6f4"),
    axis.text = element_text(color = "#bac2de"),
    axis.title = element_text(color = "#cdd6f4", face = "bold"),
    plot.title = element_text(color = "#00ff88", face = "bold", size = 20),
    plot.subtitle = element_text(color = "#a6adc8", size = 16),
    plot.margin = margin(t = 15, r = 30, b = 15, l = 20),
    
    axis.text.x = element_text(angle = x_angle, hjust = if (x_angle > 0) 1 else 0.5),
    
    # Legend customization
    legend.position = "top",
    legend.background = element_rect(fill = "#181825", color = NA),
    legend.key = element_rect(fill = "#181825", color = NA),
    legend.text = element_text(color = "#cdd6f4"),
    legend.title = element_text(color = "#00ff88", face = "bold")
  )

show(p)

ggsave(glue("plots/Conflict_vertices/{graph}.pdf"), plot = p, width = 14, height = 7)

head(conflict_track)





rm(conflict_track)


