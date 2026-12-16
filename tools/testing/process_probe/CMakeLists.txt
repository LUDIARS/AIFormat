# aiformat_common の run_process のテストが起動する、ふるまいの分かっている子プロセス。
# 独自の main を持つので tests/ の外に置く (§C3.2)。配布物には含めない。
aiformat_add_app(aiformat_process_probe
    OUTPUT_NAME aiformat-process-probe
    SOURCES
        main.cpp)
