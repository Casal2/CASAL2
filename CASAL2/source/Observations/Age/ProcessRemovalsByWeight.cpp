/**
 * @file ProcessRemovalsByWeight.cpp
 *
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 */

// Headers
#include "ProcessRemovalsByWeight.h"

#include <algorithm>
#include <boost/algorithm/string/join.hpp>
#include <boost/algorithm/string/replace.hpp>
#include <boost/algorithm/string/split.hpp>
#include <boost/algorithm/string/trim_all.hpp>
#include <iterator>

#include "../../Partition/Accessors/Cached/CombinedCategories.h"
#include "AgeLengths/AgeLength.h"
#include "Categories/Categories.h"
#include "Model/Model.h"
#include "Partition/Accessors/All.h"
#include "TimeSteps/Manager.h"
#include "Utilities/Map.h"
#include "Utilities/Math.h"
#include "Utilities/To.h"
#include "Utilities/Vector.h"

// Namespaces
namespace niwa {
namespace observations {
namespace age {

/**
 * Default constructor
 */
ProcessRemovalsByWeight::ProcessRemovalsByWeight(shared_ptr<Model> model) : Observation(model) {
  obs_table_ = parameters_.BindTable(PARAM_OBS, "Table of observed values");
  obs_table_->set_requires_columns(false);
  error_values_table_ = parameters_.BindTable(PARAM_ERROR_VALUES, "The table of error values of the observed values (note that the units depend on the likelihood)");
  error_values_table_->set_requires_columns(false);

  // clang-format off
  parameters_.Bind<string>(PARAM_MORTALITY_PROCESS, &process_label_, "The label of the mortality instantaneous process for the observation");
  parameters_.Bind<string>(PARAM_METHOD_OF_REMOVAL, &method_, "The label of observed method of removals")->set_default_value("");
  parameters_.Bind<string>(PARAM_TIME_STEP, &time_step_label_, "The time step to execute in");
  parameters_.Bind<unsigned>(PARAM_YEARS, &years_, "The years for which there are observations");
  parameters_.Bind<Double>(PARAM_PROCESS_ERRORS, &process_error_values_, "The process error")->set_is_optional(true);
  parameters_.Bind<Double>(PARAM_LENGTH_WEIGHT_CV, &length_weight_cv_, "The CV for the length-weight relationship")->set_default_value(0.10); 
  parameters_.Bind<string>(PARAM_LENGTH_WEIGHT_DISTRIBUTION, &length_weight_distribution_label_, "The distribution of the length-weight relationship")
    ->set_default_value(PARAM_NORMAL);
  parameters_.Bind<double>(PARAM_LENGTH_BINS, &length_bins_, "The length bins")->set_is_optional(true);
  parameters_.Bind<double>(PARAM_LENGTH_BINS_N, &length_bins_n_, "The average number in each length bin");
  parameters_.Bind<string>(PARAM_UNITS, &units_, "The units for the weight bins (grams, kilograms (kgs), or tonnes)")->set_default_value(PARAM_KGS);
  parameters_.Bind<Double>(PARAM_FISHBOX_WEIGHT, &fishbox_weight_, "The target weight of each box")->set_default_value(20.0); 
  parameters_.Bind<double>(PARAM_WEIGHT_BINS, &weight_bins_, "The weight bins");
  // clang-format on

  mean_proportion_method_ = false;

  RegisterAsAddressable(PARAM_PROCESS_ERRORS, &process_error_values_);

  allowed_likelihood_types_ = {PARAM_LOGNORMAL, PARAM_MULTINOMIAL};
  allowed_mortality_types_  = {PARAM_MORTALITY_INSTANTANEOUS};
}

/**
 * Validate configuration file parameters
 */
void ProcessRemovalsByWeight::DoValidate() {
  number_length_bins_            = length_bins_.size();
  number_weight_bins_            = weight_bins_.size();
  unsigned expected_column_count = number_weight_bins_ * category_labels_.size() + 1;  // +1 for the year column

  parameters_.ValidateVector(PARAM_YEARS)->IsModelYear()->DefaultToAllModelYears();
  parameters_.Validate(PARAM_LENGTH_WEIGHT_CV)->GreaterThan(0.0);
  parameters_.Validate(PARAM_LENGTH_WEIGHT_DISTRIBUTION)->IsInList({PARAM_NORMAL, PARAM_LOGNORMAL});
  parameters_.Validate(PARAM_UNITS)->IsInList({PARAM_GRAMS, PARAM_KGS, PARAM_KILOGRAMS, PARAM_TONNES});
  parameters_.Validate(PARAM_FISHBOX_WEIGHT)->GreaterThan(0.0);
  parameters_.ValidateVector(PARAM_LENGTH_BINS)->IsLengthBin()->IsInIncreasingOrder()->DefaultToAllModelLengthBins();
  parameters_.ValidateVector(PARAM_PROCESS_ERRORS)
      ->GreaterThanOrEqualTo(0.0)
      ->ExpandToSameNumberOfElementsAs(PARAM_YEARS)
      ->SameNumberOfElementsAs(PARAM_YEARS)
      ->DefaultValue(0.0, years_.size());
  parameters_.ValidateVector(PARAM_LENGTH_BINS_N)->SameNumberOfElementsAs(PARAM_LENGTH_BINS)->GreaterThan(0.0);
  parameters_.ValidateVector(PARAM_WEIGHT_BINS)->GreaterThan(0.0)->IsInIncreasingOrder();

  // How many elements are expected in our observed table;
  if (length_weight_distribution_label_ == PARAM_NORMAL)
    length_weight_distribution_ = Distribution::kNormal;
  else if (length_weight_distribution_label_ == PARAM_LOGNORMAL)
    length_weight_distribution_ = Distribution::kLogNormal;
  else
    LOG_CODE_ERROR() << "The length-weight distribution '" << length_weight_distribution_label_ << "' is not valid.";

  parameters_.ValidateTable(PARAM_OBS)
      ->Rows(years_.size(), "Number of rows in the observation table must match the number of years provided")
      ->Columns(expected_column_count, "Expected year, observation values, and error value columns in the observation table")
      ->ColumnIsYear(0, "First column of the observation table must be a model year")
      ->DoubleDataRange(1, expected_column_count - 1, "All columns except the first must be a double value (data + error value) for the observation")
      ->GreaterThanOrEqualToForRange(1u, expected_column_count - 1, 0.0);

  parameters_.ValidateTable(PARAM_ERROR_VALUES)
      ->Rows(years_.size(), "Number of rows in the error values table must match the number of years provided")
      ->ExpandColumnsTo(category_labels_.size(), 1u)
      ->Columns(category_labels_.size() + 1, "Expected year and error value columns in the error values table")
      ->ColumnIsYear(0, "First column of the error values table must be a model year")
      ->DoubleDataRange(1, category_labels_.size(), "All columns except the first must be a double value (error values) for the observation")
      ->GreaterThanOrEqualToForRange(1, category_labels_.size(), 0.0);

  if (length_plus_ & !model()->length_plus())
    LOG_ERROR_P(PARAM_LENGTH_PLUS)
        << "you have specified a plus group on this observation, but the global length bins don't have a plus group. This is an inconsistency that must be fixed. Try changing the model plus group to false or this plus group to true";

  process_errors_by_year_ = utilities::Map::create(years_, process_error_values_);
  proportions_            = obs_table_->MapColumnsToYearAndCategory(category_labels_, 0u, 1u, expected_column_count - 1);
  error_values_           = error_values_table_->MapColumnsToYearAndCategory(category_labels_, 0u, 1u, category_labels_.size());
}

/**
 * Build any runtime relationships we may have and ensure
 * the labels for other objects are valid.
 */
void ProcessRemovalsByWeight::DoBuild() {
  partition_ = CombinedCategoriesPtr(new niwa::partition::accessors::CombinedCategories(model(), category_labels_));
  // flag age-length to Build age-length matrix for these years
  auto partition_iter = partition_->Begin();
  for (unsigned category_offset = 0; category_offset < category_labels_.size(); ++category_offset, ++partition_iter) {
    auto category_iter = partition_iter->begin();
    for (; category_iter != partition_iter->end(); ++category_iter) (*category_iter)->age_length_->BuildAgeLengthMatrixForTheseYears(years_);
  }

  length_results_.resize(number_length_bins_ * category_labels_.size(), 0.0);
  weight_results_.resize(number_weight_bins_ * category_labels_.size(), 0.0);

  auto time_step = model()->managers()->time_step()->GetTimeStep(time_step_label_);
  if (!time_step) {
    LOG_FATAL_P(PARAM_TIME_STEP) << "Time step label " << time_step_label_ << " was not found.";
  } else {
    auto process             = time_step->SubscribeToProcess(this, years_, process_label_);
    mortality_instantaneous_ = dynamic_cast<MortalityInstantaneous*>(process);
  }

  if (mortality_instantaneous_ == nullptr)
    LOG_FATAL() << "The observation " << label_ << " can be used with Process type " << PARAM_MORTALITY_INSTANTANEOUS << " only. Process " << process_label_
                << " was not found or has retained catch characteristics specified.";

  // Need to split the categories if any are combined for checking
  vector<string> temp_split_category_labels, split_category_labels;

  for (const string& category_label : category_labels_) {
    boost::split(temp_split_category_labels, category_label, boost::is_any_of("+"));
    for (const string& split_category_label : temp_split_category_labels) {
      split_category_labels.push_back(split_category_label);
    }
  }

  // Need to make this a vector so it is compatible with the function
  vector<string> methods;
  methods.push_back(method_);

  // Do some checks so that the observation and process are compatible
  if (!mortality_instantaneous_->check_methods_for_removal_obs(methods))
    LOG_FATAL_P(PARAM_METHOD_OF_REMOVAL) << "could not find all these methods in the instantaneous_mortality process labeled " << process_label_
                                         << ". Check that the methods are compatible with this process";
  if (!mortality_instantaneous_->check_categories_in_methods_for_removal_obs(methods, split_category_labels))
    LOG_FATAL_P(PARAM_CATEGORIES) << "could not find all these categories in the instantaneous_mortality process labeled " << process_label_
                                  << ". Check that the categories are compatible with this process";
  if (!mortality_instantaneous_->check_years_in_methods_for_removal_obs(years_, methods))
    LOG_FATAL_P(PARAM_YEARS) << "could not find catches in all years in the instantaneous_mortality process labeled " << process_label_
                             << ". Check that the years are compatible with this process";

  fishery_ndx_to_get_catch_at_info_ = mortality_instantaneous_->get_fishery_ndx_for_catch_at(methods);
  vector<unsigned> category_ndxs    = mortality_instantaneous_->get_category_ndx_for_catch_at(split_category_labels);
  for (unsigned category_ndx = 0; category_ndx < split_category_labels.size(); ++category_ndx)
    category_lookup_for_ndx_to_get_catch_at_info_[split_category_labels[category_ndx]] = category_ndxs[category_ndx];
  year_ndx_to_get_catch_at_info_ = mortality_instantaneous_->get_year_ndx_for_catch_at(years_);

  length_weight_cv_adj_.resize(number_length_bins_);
  for (unsigned i = 0; i < number_length_bins_; ++i) {
    length_weight_cv_adj_[i] = length_weight_cv_ / length_bins_n_[i];
  }

  // set up length bins and weight bins with an extra value based on the last two bin values
  // for use in distribution2() with the plus group flag set to false
  length_plus_      = false;
  length_bins_plus_ = length_bins_;
  length_bins_plus_.push_back(length_bins_[number_length_bins_ - 1] + (length_bins_[number_length_bins_ - 1] - length_bins_[number_length_bins_ - 2]));

  weight_plus_      = false;
  weight_bins_plus_ = weight_bins_;
  weight_bins_plus_.push_back(weight_bins_[number_weight_bins_ - 1] + (weight_bins_[number_weight_bins_ - 1] - weight_bins_[number_weight_bins_ - 2]));

  auto age_data_size = model()->age_spread();
  partition_iter     = partition_->Begin();  // vector<vector<partition::Category> >
  for (unsigned category_offset = 0; category_offset < category_labels_.size(); ++category_offset, ++partition_iter) {
    LOG_FINE() << "category: " << category_labels_[category_offset];
    auto category_iter = partition_iter->begin();
    for (; category_iter != partition_iter->end(); ++category_iter) {
      auto category_name = (*category_iter)->name_;
      LOG_FINE() << "category name: " << category_name;

      // this should go elsewhere; when are partitions initialised?
      if (map_age_weight_matrix_[category_labels_[category_offset]][category_name].size() == 0) {
        LOG_FINE() << "initialising age-length-weight matrices";

        map_age_length_matrix_[category_labels_[category_offset]][category_name].resize(age_data_size);
        map_age_weight_matrix_[category_labels_[category_offset]][category_name].resize(age_data_size);
        for (unsigned i = 0; i < age_data_size; ++i) {
          map_age_length_matrix_[category_labels_[category_offset]][category_name][i].resize(number_length_bins_, 0.0);
          map_age_weight_matrix_[category_labels_[category_offset]][category_name][i].resize(number_weight_bins_, 0.0);
        }

        map_length_weight_matrix_[category_labels_[category_offset]][category_name].resize(number_length_bins_);
        for (unsigned i = 0; i < number_length_bins_; ++i) {
          map_length_weight_matrix_[category_labels_[category_offset]][category_name][i].resize(number_weight_bins_, 0.0);
        }
      }
    }
  }

  // get the units specified in the age-length relationship (returns length_weight_->weight_units())
  // weight_units    = age_length->weight_units();
  string weight_units = model()->base_weight_units();  // since age_length->GetMeanWeight() returns the model weight units, per Craig Marsh 2021-07-07
  unit_multiplier_    = 1.0;
  // what value to multiply weight_units by to get units_
  if ((units_ == PARAM_TONNES) && (weight_units == PARAM_KGS || weight_units == PARAM_KILOGRAMS))
    unit_multiplier_ = 0.001;
  else if (units_ == PARAM_GRAMS && (weight_units == PARAM_KGS || weight_units == PARAM_KILOGRAMS))
    unit_multiplier_ = 1000;

  if ((units_ == PARAM_KGS || units_ == PARAM_KILOGRAMS) && (weight_units == PARAM_TONNES))
    unit_multiplier_ = 1000;
  else if (units_ == PARAM_GRAMS && (weight_units == PARAM_TONNES))
    unit_multiplier_ = 1000000;

  if ((units_ == PARAM_KGS || units_ == PARAM_KILOGRAMS) && (weight_units == PARAM_GRAMS))
    unit_multiplier_ = 0.0001;
  else if (units_ == PARAM_TONNES && (weight_units == PARAM_GRAMS))
    unit_multiplier_ = 0.0000001;
}

/**
 * This method is called at the start of the targeted
 * time step for this observation.
 *
 * At this point we need to build our cache for the partition
 * structure to use with any interpolation
 */
void ProcessRemovalsByWeight::PreExecute() {
  LOG_FINEST() << "Entering observation " << label_;
  if (partition_->Size() != proportions_[model()->current_year()].size())
    LOG_CODE_ERROR() << "partition_->Size() != proportions_[model->current_year()].size()";
}

/**
 * Execute the ProcessRemovalsByWeight expected values calculations
 */
void ProcessRemovalsByWeight::Execute() {
  LOG_TRACE();
  /**
   * Verify our cached partition and partition sizes are correct
   */
  //  auto categories = model_->categories();
  unsigned             year           = model()->current_year();
  std::pair<bool, int> this_year_iter = utilities::findInVector(years_, year);
  if (!this_year_iter.first)
    LOG_CODE_ERROR() << "if(!this_year_iter.first)";

  unsigned time_step      = model()->managers()->time_step()->current_time_step();
  auto     partition_iter = partition_->Begin();  // vector<vector<partition::Category> >

  Double mean_length;
  Double mean_weight;
  Double std_dev;

  // vector<Double> numbers_at_length(number_length_bins_);
  vector<Double> numbers_at_weight(number_weight_bins_);
  // vector<Double> expected_values_length(number_length_bins_);
  vector<Double> expected_values_weight(number_weight_bins_);

  for (unsigned category_offset = 0; category_offset < category_labels_.size(); ++category_offset, ++partition_iter) {
    LOG_FINE() << "category: " << category_labels_[category_offset];
    Double start_value   = 0.0;
    Double end_value     = 0.0;
    Double number_at_age = 0.0;

    // std::fill(expected_values_length.begin(), expected_values_length.end(), 0.0);
    std::fill(expected_values_weight.begin(), expected_values_weight.end(), 0.0);

    auto category_iter = partition_iter->begin();
    for (; category_iter != partition_iter->end(); ++category_iter) {
      auto category_name = (*category_iter)->name_;
      LOG_FINE() << "category name: " << category_name;
      vector<Double>& Removals_at_age = mortality_instantaneous_->get_catch_at_by_year_fishery_category(
          year_ndx_to_get_catch_at_info_[this_year_iter.second], fishery_ndx_to_get_catch_at_info_[0], category_lookup_for_ndx_to_get_catch_at_info_[(*category_iter)->name_]);

      bool no_length_weight_change = true;

      for (unsigned j = 0; j < number_length_bins_; ++j) {
        // NOTE: hardcoded for now with minimum age (used to get cv[year][time_step][age])
        mean_weight = unit_multiplier_ * (*category_iter)->age_length_->mean_weight_by_length(length_bins_[j], (*category_iter)->min_age_, year, time_step);
        LOG_FINEST() << "Mean weight at length " << length_bins_[j] << " (CVs for age " << (*category_iter)->min_age_ << "): " << mean_weight
                     << " mean weight = " << (*category_iter)->age_length_->mean_weight_by_length(length_bins_[j], (*category_iter)->min_age_, year, time_step)
                     << " multiplier = " << unit_multiplier_;

        std_dev = length_weight_cv_adj_[j] * mean_weight;
        Double distribution_mean = mean_weight;
        Double distribution_sd   = std_dev;
        if (!(distribution_mean > 0.0 && distribution_sd > 0.0) && model()->FlagInvalidEvaluation("a mean weight at length was not positive in observation " + label_)) {
          distribution_mean = 1.0;  // the evaluation is invalid; a safe value lets the iteration complete
          distribution_sd   = 1.0;
        }
        auto tmp_vec = utilities::math::distribution2(weight_bins_plus_, weight_plus_, length_weight_distribution_, distribution_mean, distribution_sd);

        // update the length-weight matrix only if necessary
        if (utilities::math::Sum(tmp_vec) > 0
            && utilities::math::Sum(map_length_weight_matrix_[category_labels_[category_offset]][category_name][j]) == utilities::math::Sum(tmp_vec)) {
          break;
        }

        no_length_weight_change = false;

        map_length_weight_matrix_[category_labels_[category_offset]][category_name][j] = tmp_vec;

        LOG_FINE() << "Fraction of weight_bin[0] at length " << length_bins_[j] << " for age " << (*category_iter)->min_age_ << ": "
                   << map_length_weight_matrix_[category_labels_[category_offset]][category_name][j][0] << " size "
                   << map_length_weight_matrix_[category_labels_[category_offset]][category_name][j].size();
        for (unsigned k = 0; k < number_weight_bins_; ++k) {
          LOG_FINEST() << "map_length_weight_matrix_[category_labels_[category_offset]][category_name]: fraction of weight " << weight_bins_[k] << " at length " << length_bins_[j]
                       << " (CVs for age " << (*category_iter)->min_age_ << "): " << map_length_weight_matrix_[category_labels_[category_offset]][category_name][j][k];
        }
      }

      LOG_FINE() << "number_length_bins_ " << number_length_bins_ << " number_weight_bins_ " << number_weight_bins_ << " age spread " << model()->age_spread();
      LOG_FINE() << "category data size (number of ages) " << (*category_iter)->data_.size();

      Double total_number_at_age = utilities::math::Sum(Removals_at_age);

      for (unsigned data_offset = 0; data_offset < (*category_iter)->data_.size(); ++data_offset) {
        unsigned age = ((*category_iter)->min_age_ + data_offset);
        // Calculate the age structure removed from the fishing process
        number_at_age = Removals_at_age[data_offset];
        LOG_FINEST() << "Numbers at age " << age << ": " << number_at_age;

        mean_length = (*category_iter)->age_length_->mean_length(time_step, age);
        LOG_FINEST() << "Mean length at age " << age << ": " << mean_length;

        std_dev = (*category_iter)->age_length_->cv(year, time_step, age) * mean_length;
        Double distribution_mean = mean_length;
        Double distribution_sd   = std_dev;
        if (!(distribution_mean > 0.0 && distribution_sd > 0.0) && model()->FlagInvalidEvaluation("a mean length at age was not positive in observation " + label_)) {
          distribution_mean = 1.0;  // the evaluation is invalid; a safe value lets the iteration complete
          distribution_sd   = 1.0;
        }
        auto tmp_vec = utilities::math::distribution2(length_bins_plus_, length_plus_, (*category_iter)->age_length_->distribution(), distribution_mean, distribution_sd);

        // update the age-length (and the age-weight) matrix only if necessary
        if (no_length_weight_change && utilities::math::Sum(tmp_vec) > 0
            && utilities::math::Sum(map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset]) == utilities::math::Sum(tmp_vec)) {
          continue;
        }

        map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset] = tmp_vec;

        LOG_FINE() << "Fraction of length_bin[0] at age " << age << ": " << map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset][0] << " size "
                   << map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset].size();
        for (unsigned j = 0; j < number_length_bins_; ++j) {
          LOG_FINEST() << "map_age_length_matrix_[category_labels_[category_offset]][category_name]: fraction of length " << length_bins_[j] << " at age " << age << ": "
                       << map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset][j];
        }

        // Multiply by number_at_age
        // std::transform(map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset].begin(),
        // map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset].end(),
        // map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset].begin(), std::bind(std::multiplies<Double>(), std::placeholders::_1,
        // number_at_age));
        for (unsigned k = 0; k < number_weight_bins_; ++k) {
          Double tmp = 0.0;
          for (unsigned j = 0; j < number_length_bins_; ++j) {
            tmp += map_age_length_matrix_[category_labels_[category_offset]][category_name][data_offset][j]
                   * map_length_weight_matrix_[category_labels_[category_offset]][category_name][j][k];
          }
          map_age_weight_matrix_[category_labels_[category_offset]][category_name][data_offset][k] = tmp * number_at_age / total_number_at_age;
          LOG_FINEST() << "map_age_weight_matrix_[category_labels_[category_offset]][category_name][" << data_offset << "][" << k << "] = " << tmp << " * " << number_at_age
                       << " / " << total_number_at_age;
        }
        LOG_FINE() << "Fraction of weight_bin[0] at age " << age << ": " << map_age_weight_matrix_[category_labels_[category_offset]][category_name][data_offset][0] << " size "
                   << map_age_weight_matrix_[category_labels_[category_offset]][category_name][data_offset].size();
      }
      // numbers_at_weight.assign(map_age_weight_matrix_[category_labels_[category_offset]][category_name][0].size(), 0.0);
      std::fill(numbers_at_weight.begin(), numbers_at_weight.end(), 0.0);
      for (unsigned i = 0; i < map_age_weight_matrix_[category_labels_[category_offset]][category_name].size(); ++i) {
        for (unsigned j = 0; j < map_age_weight_matrix_[category_labels_[category_offset]][category_name][i].size(); ++j) {
          numbers_at_weight[j] += map_age_weight_matrix_[category_labels_[category_offset]][category_name][i][j];
        }
      }

      // for (unsigned length_offset = 0; length_offset < number_length_bins_; ++length_offset) {
      //   LOG_FINEST() << " numbers for length bin : " << length_bins_[length_offset] << " = " << numbers_at_length[length_offset];
      //   expected_values_length[length_offset] += numbers_at_length[length_offset];

      //   LOG_FINE() << "----------";
      //   LOG_FINE() << "Category: " << category_name << " at length " << length_bins_[length_offset];
      //   LOG_FINE() << "start_value: " << start_value << "; end_value: " << end_value << "; final_value: " << numbers_at_length[length_offset];
      //   LOG_FINE() << "expected_value becomes: " << expected_values_length[length_offset];
      // }

      for (unsigned weight_offset = 0; weight_offset < number_weight_bins_; ++weight_offset) {
        LOG_FINEST() << "numbers for weight bin : " << weight_bins_[weight_offset] << " = " << numbers_at_weight[weight_offset];
        expected_values_weight[weight_offset] += numbers_at_weight[weight_offset];

        LOG_FINE() << "----------";
        LOG_FINE() << "Category: " << category_name << " at weight " << weight_bins_[weight_offset];
        LOG_FINE() << "start_value: " << start_value << "; end_value: " << end_value << "; final_value: " << numbers_at_weight[weight_offset];
        LOG_FINE() << "expected_value becomes: " << expected_values_weight[weight_offset];
      }
    }

    if (expected_values_weight.size() != proportions_[model()->current_year()][category_labels_[category_offset]].size())
      LOG_CODE_ERROR() << "expected_values_weight.size(" << expected_values_weight.size() << ") != proportions_[category_offset].size("
                       << proportions_[model()->current_year()][category_labels_[category_offset]].size() << ")";

    for (unsigned i = 0; i < expected_values_weight.size(); ++i) {
      SaveComparison(category_labels_[category_offset], 0, weight_bins_[i], expected_values_weight[i], proportions_[model()->current_year()][category_labels_[category_offset]][i],
                     process_errors_by_year_[model()->current_year()], error_values_[model()->current_year()][category_labels_[category_offset]][0], 0.0, delta_, 0.0);
    }
  }
}

/**
 * This method is called at the end of a model iteration
 * to calculate the score for the observation.
 */
void ProcessRemovalsByWeight::CalculateScore() {
  /**
   * Simulate or generate results
   * During simulation mode we'll simulate results for this observation
   */
  LOG_FINEST() << "Calculating neglogLikelihood for observation = " << label_;

  if (model()->run_mode() == RunMode::kSimulation) {
    likelihood_->SimulateObserved(comparisons_);
    for (auto& iter : comparisons_) {
      double total = 0.0;
      for (auto& comparison : iter.second) total += comparison.observed_;
      for (auto& comparison : iter.second) comparison.observed_ /= total;
    }
  } else {
    /**
     * Convert the expected_values in to a proportion
     */
    for (unsigned year : years_) {
      Double running_total = 0.0;
      for (obs::Comparison comparison : comparisons_[year]) {
        running_total += comparison.expected_;
      }
      for (obs::Comparison& comparison : comparisons_[year]) {
        if (running_total != 0.0)
          comparison.expected_ = comparison.expected_ / running_total;
        else
          comparison.expected_ = 0.0;
      }
    }
    likelihood_->GetScores(comparisons_);
    for (unsigned year : years_) {
      scores_[year] = likelihood_->GetInitialScore(comparisons_, year);
      LOG_FINEST() << "-- Observation neglogLikelihood calculation";
      LOG_FINEST() << "[" << year << "] Initial neglogLikelihood:" << scores_[year];
      for (obs::Comparison comparison : comparisons_[year]) {
        LOG_FINEST() << "[" << year << "] + neglogLikelihood: " << comparison.score_;
        scores_[year] += comparison.score_;
      }
    }

    LOG_FINEST() << "Finished calculating neglogLikelihood for = " << label_;
  }
}

} /* namespace age */
} /* namespace observations */
} /* namespace niwa */
