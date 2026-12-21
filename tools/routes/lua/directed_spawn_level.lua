-- Raise the farm's directed-spawn level cap so the spawner inserts more records.
instance.SetDirectedSpawnLevel(1, {
  { "v_car_gman_drive", "vehicle_engage", 2, 0, 15, "DIRECTED" },
  { "v_truck_army_drive", "vehicle_engage", 2, 10, 20, "DIRECTED" },
})
instance.SetDirectedSpawnLevel(2, {
  { "v_car_gman_drive", "vehicle_engage", 2, 0, 15, "DIRECTED" },
})
instance.SetDirectedSpawnLevelCap(4)
OUT = "directed spawn levels set"
