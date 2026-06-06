#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../sanitizer.h"
#include "doctest.h"

using deadlock_detector::MutexLockOrderGraph;

TEST_CASE("freshly_constructed_graph_contains_no_vertices_and_no_edges") {
  MutexLockOrderGraph empty_graph;
  CHECK(empty_graph.GetVertexCount() == 0);
  CHECK_FALSE(empty_graph.DoesEdgeExist(100, 200));
  CHECK(empty_graph.DoesPathExist(100, 100));
  CHECK_FALSE(empty_graph.DoesPathExist(100, 200));
}

TEST_CASE("registering_single_edge_creates_two_vertices_and_no_cycle") {
  MutexLockOrderGraph single_edge_graph;
  CHECK_FALSE(single_edge_graph.RegisterLockAcquisitionOrder(1, 2));
  CHECK(single_edge_graph.DoesEdgeExist(1, 2));
  CHECK_FALSE(single_edge_graph.DoesEdgeExist(2, 1));
  CHECK(single_edge_graph.DoesPathExist(1, 2));
  CHECK_FALSE(single_edge_graph.DoesPathExist(2, 1));
  CHECK(single_edge_graph.GetVertexCount() == 2);
}

TEST_CASE("self_loop_edge_is_ignored_and_never_registered") {
  MutexLockOrderGraph self_loop_graph;
  CHECK_FALSE(self_loop_graph.RegisterLockAcquisitionOrder(7, 7));
  CHECK_FALSE(self_loop_graph.DoesEdgeExist(7, 7));
  CHECK(self_loop_graph.RetrieveCycle(7, 7).empty());
}

TEST_CASE("path_traversal_follows_transitive_edges_correctly") {
  MutexLockOrderGraph transitive_graph;
  transitive_graph.RegisterLockAcquisitionOrder(10, 20);
  transitive_graph.RegisterLockAcquisitionOrder(20, 30);
  transitive_graph.RegisterLockAcquisitionOrder(30, 40);
  CHECK(transitive_graph.DoesPathExist(10, 40));
  CHECK(transitive_graph.DoesPathExist(20, 40));
  CHECK_FALSE(transitive_graph.DoesPathExist(40, 10));
}

TEST_CASE("two_way_lock_acquisition_creates_two_node_cycle") {
  MutexLockOrderGraph cycle_graph;
  CHECK_FALSE(cycle_graph.RegisterLockAcquisitionOrder(1, 2));
  CHECK(cycle_graph.RegisterLockAcquisitionOrder(2, 1));
  std::vector<uintptr_t> cycle_result = cycle_graph.RetrieveCycle(2, 1);
  REQUIRE(cycle_result.size() == 3);
  CHECK(cycle_result.front() == 2);
  CHECK(cycle_result.back() == 2);
  CHECK(cycle_result[1] == 1);
}

TEST_CASE("three_mutex_chain_closing_forms_triple_cycle") {
  MutexLockOrderGraph triple_graph;
  CHECK_FALSE(triple_graph.RegisterLockAcquisitionOrder(10, 20));
  CHECK_FALSE(triple_graph.RegisterLockAcquisitionOrder(20, 30));
  CHECK(triple_graph.RegisterLockAcquisitionOrder(30, 10));
  std::vector<uintptr_t> cycle_result = triple_graph.RetrieveCycle(30, 10);
  REQUIRE(cycle_result.size() == 4);
  CHECK(cycle_result.front() == 30);
  CHECK(cycle_result.back() == 30);
}

TEST_CASE("shared_target_diamond_structure_produces_no_false_cycle") {
  MutexLockOrderGraph diamond_graph;
  CHECK_FALSE(diamond_graph.RegisterLockAcquisitionOrder(1, 2));
  CHECK_FALSE(diamond_graph.RegisterLockAcquisitionOrder(1, 3));
  CHECK_FALSE(diamond_graph.RegisterLockAcquisitionOrder(2, 4));
  CHECK_FALSE(diamond_graph.RegisterLockAcquisitionOrder(3, 4));
  CHECK(diamond_graph.RetrieveCycle(1, 4).empty());
  CHECK_FALSE(diamond_graph.DoesPathExist(4, 1));
  CHECK_FALSE(diamond_graph.DoesPathExist(4, 2));
}

TEST_CASE("repeated_identical_edge_does_not_falsely_signal_cycle") {
  MutexLockOrderGraph duplicate_edge_graph;
  duplicate_edge_graph.RegisterLockAcquisitionOrder(1, 2);
  CHECK_FALSE(duplicate_edge_graph.RegisterLockAcquisitionOrder(1, 2));
  CHECK(duplicate_edge_graph.GetVertexCount() == 2);
}

TEST_CASE("reset_operation_clears_all_graph_state") {
  MutexLockOrderGraph graph_to_reset;
  graph_to_reset.RegisterLockAcquisitionOrder(1, 2);
  graph_to_reset.RegisterLockAcquisitionOrder(2, 3);
  graph_to_reset.ResetGraph();
  CHECK(graph_to_reset.GetVertexCount() == 0);
  CHECK_FALSE(graph_to_reset.DoesEdgeExist(1, 2));
  CHECK_FALSE(graph_to_reset.DoesPathExist(1, 3));
}

TEST_CASE("long_linear_chain_closing_into_cycle_reconstructs_full_path") {
  MutexLockOrderGraph long_chain_graph;
  long_chain_graph.RegisterLockAcquisitionOrder(1, 2);
  long_chain_graph.RegisterLockAcquisitionOrder(2, 3);
  long_chain_graph.RegisterLockAcquisitionOrder(3, 4);
  long_chain_graph.RegisterLockAcquisitionOrder(4, 5);
  CHECK(long_chain_graph.RegisterLockAcquisitionOrder(5, 1));
  std::vector<uintptr_t> cycle_result = long_chain_graph.RetrieveCycle(5, 1);
  REQUIRE(cycle_result.size() == 6);
  CHECK(cycle_result.front() == 5);
  CHECK(cycle_result.back() == 5);
  CHECK(cycle_result[1] == 1);
  CHECK(cycle_result[2] == 2);
  CHECK(cycle_result[3] == 3);
  CHECK(cycle_result[4] == 4);
}
