#
# Pokemon Transfer Lab constraints
#
# PLL outputs: general[0] clk_vid 7.425 MHz, general[1] clk_vid90, general[2] clk_sys 29.7 MHz.
# clk_vid and clk_sys come from one PLL and are timed together (video is taken
# from the SoC's clock domain into clk_vid). The APF bridge (clk_74a) is
# asynchronous to both: pocket_files crosses with toggles and two-flop copies.
#

set_clock_groups -asynchronous \
 -group { bridge_spiclk } \
 -group { clk_74a } \
 -group { clk_74b } \
 -group { ic|mp1|mf_pllbase_inst|altera_pll_i|general[0].gpll~PLL_OUTPUT_COUNTER|divclk \
          ic|mp1|mf_pllbase_inst|altera_pll_i|general[2].gpll~PLL_OUTPUT_COUNTER|divclk } \
 -group { ic|mp1|mf_pllbase_inst|altera_pll_i|general[1].gpll~PLL_OUTPUT_COUNTER|divclk }
