/**
 * @file Dummy.Test.cpp
 * @brief Tests for the placeholder MCMC used for types from another library
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 */
#ifdef TESTMODE

// headers
#include "Dummy.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "../../TestResources/MockClasses/Model.h"

// namespaces
namespace niwa {

/**
 * A Dummy accepts any parameters, including ones its real type would reject,
 * and reads only the label, type and active flag
 */
TEST(MCMC_Dummy, Validate_IgnoresOtherParameters) {
  shared_ptr<MockModel> model = std::make_shared<MockModel>();
  mcmcs::Dummy          dummy(model);

  ParameterList& parameters = dummy.parameters();
  parameters.Add(PARAM_LABEL, "placeholder", __FILE__, __LINE__);
  parameters.Add(PARAM_TYPE, "NUTS", __FILE__, __LINE__);
  parameters.Add(PARAM_ACTIVE, "false", __FILE__, __LINE__);
  parameters.Add(PARAM_LENGTH, "not_a_number", __FILE__, __LINE__);
  parameters.Add("an_unknown_parameter", "1", __FILE__, __LINE__);

  ASSERT_NO_THROW(dummy.Validate());
  EXPECT_EQ("placeholder", dummy.label());
  EXPECT_EQ(PARAM_NUTS, dummy.type());
  EXPECT_FALSE(dummy.active());
}

/**
 * Executing a Dummy is an error that names the library the type needs
 */
TEST(MCMC_Dummy, Execute_IsFatalAndNamesTheLibrary) {
  shared_ptr<MockModel> model = std::make_shared<MockModel>();
  mcmcs::Dummy          dummy(model);
  dummy.parameters().Add(PARAM_TYPE, PARAM_NUTS, __FILE__, __LINE__);
  dummy.Validate();

  try {
    dummy.Execute(nullptr);
    FAIL() << "Execute should have been fatal";
  } catch (const string& message) {
    EXPECT_NE(string::npos, message.find("casal2_adolc")) << message;
  }

  mcmcs::Dummy random_walk(model);
  random_walk.parameters().Add(PARAM_TYPE, PARAM_RANDOMWALK, __FILE__, __LINE__);
  random_walk.Validate();
  try {
    random_walk.Execute(nullptr);
    FAIL() << "Execute should have been fatal";
  } catch (const string& message) {
    EXPECT_NE(string::npos, message.find("casal2_release")) << message;
  }
}

}  // namespace niwa
#endif  // TESTMODE
